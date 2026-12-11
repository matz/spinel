/* result_key.c -- one program's result-cache question, in one process.
 *
 *   result_key key SRC CFILE IDENT [SIDECAR...]
 *   result_key lookup KEY_OUT RESULT_OUT SRC CFILE IDENT [SIDECAR...]
 *
 * These are tools/result_cache.sh's `key` and `lookup`, which define them and
 * explain the rules; the keys are the same keys. A gate over an unchanged
 * tree asks for one key per program and does nothing else for most of them.
 * As shell that is some twenty processes a program (the scans for the
 * no-cache identifiers, a hasher per file, the lookup), which is most of what
 * a cached test costs where starting a process is expensive. Here it is one.
 *
 * `make result-key-test` compares the two on programs of the corpus. A change
 * to the key or to the no-cache rules goes into both files.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>

static void die(const char *msg) {
  fprintf(stderr, "result_key: %s\n", msg);
  exit(2);
}

/* ---- SHA-256 ---- */
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t n; } Sha;
static const uint32_t SHA_K[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(Sha *s, const unsigned char *p) {
  uint32_t w[64], a, b, c, d, e, f, g, h;
  for (int i = 0; i < 16; i++)
    w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
  for (int i = 0; i < 64; i++) {
    uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + SHA_K[i] + w[i];
    uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_init(Sha *s) {
  static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  memcpy(s->h, iv, sizeof iv); s->len = 0; s->n = 0;
}
static void sha_add(Sha *s, const char *p, size_t n) {
  s->len += n;
  while (n > 0) {
    size_t k = 64 - s->n; if (k > n) k = n;
    memcpy(s->buf + s->n, p, k); s->n += k; p += k; n -= k;
    if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
  }
}
static void sha_hex(Sha *s, char out[65]) {
  uint64_t bits = s->len * 8; unsigned char pad[72]; size_t k = 0;
  pad[k++] = 0x80;
  while ((s->n + k) % 64 != 56) pad[k++] = 0;
  for (int i = 7; i >= 0; i--) pad[k++] = (unsigned char)(bits >> (8 * i));
  sha_add(s, (const char *)pad, k);
  for (int i = 0; i < 8; i++) sprintf(out + 8 * i, "%08x", s->h[i]);
}

static int in_list(const char *const *list, const char *s, int len) {
  for (int i = 0; list[i]; i++)
    if ((int)strlen(list[i]) == len && memcmp(list[i], s, (size_t)len) == 0) return 1;
  return 0;
}
static char *read_all(FILE *f, size_t *len) {
  size_t cap = 1 << 16, n = 0; char *b = malloc(cap);
  if (!b) die("out of memory");
  for (;;) {
    size_t r = fread(b + n, 1, cap - n - 1, f);
    n += r;
    if (r == 0) break;
    if (cap - n < 4096) { cap *= 2; b = realloc(b, cap); if (!b) die("out of memory"); }
  }
  b[n] = 0; *len = n; return b;
}

/* ---- the no-cache rules (result_cache.sh: NC_WORDS, NC_OTHER, nocache) ---- */
static const char *const NC_WORDS[] = {
  "Time", "Process", "Benchmark", "Timeout", "Date", "DateTime", "clock_gettime", "sleep", "ENV", "Etc",
  "getenv", "isatty", "tty", "console", "winsize", "rand", "srand", "Random", "SecureRandom", "shuffle",
  "sample", "Thread", "Queue", "SizedQueue", "Mutex", "Monitor", "ConditionVariable", "Ractor", "fork",
  "spawn", "system", "exec", "popen", "Open3", "Signal", "trap", "wait_readable", "wait_writable",
  "io_wait", "scheduler", "File", "IO", "Dir", "FileUtils", "Pathname", "__dir__", "Tempfile", "Tmpdir",
  "ARGF", "DATA", "GC", "ObjectSpace", "WeakRef", "WeakMap", "define_finalizer", "Socket", "TCPServer",
  "TCPSocket", "UDPSocket", "UNIXSocket", "UNIXServer", "Addrinfo", "Net", "OpenSSL", "Resolv", 0 };
static int rc_word(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
static int rc_space(int c) { return c == ' ' || (c >= 9 && c <= 13); }
static int rc_at(const char *p, int n, int i, const char *lit) {
  int k = (int)strlen(lit);
  return i + k <= n && !memcmp(p + i, lit, (size_t)k);
}
/* 1 when the line p[0..n) opts its program out of the cache. */
static int rc_nocache_line(const char *p, int n) {
  if (rc_at(p, n, 0, "# spinel: no-cache")) return 1;
  int i = 0;
  while (i < n && rc_space((unsigned char)p[i])) i++;
  if (i < n && p[i] == '#') return 0;
  for (i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (rc_word(c) && (i == 0 || !rc_word((unsigned char)p[i - 1]))) {
      int j = i;
      while (j < n && rc_word((unsigned char)p[j])) j++;
      if (in_list(NC_WORDS, p + i, j - i)) return 1;
    }
    if (c == '`' || rc_at(p, n, i, "$$") || rc_at(p, n, i, "%x") || rc_at(p, n, i, "_nonblock")) return 1;
    if ((rc_at(p, n, i, "load") || rc_at(p, n, i, "open")) && i + 4 < n && (p[i + 4] == ' ' || p[i + 4] == '(') &&
        (i == 0 || !(p[i - 1] == '.' || rc_word((unsigned char)p[i - 1])))) return 1;
  }
  return 0;
}
/* The `kind:path` of a require on the line, as a fresh string; else 0. */
static char *rc_require(const char *p, int n) {
  static const char *const KINDS[] = { "require_relative", "require", "load", 0 };
  int i = 0;
  while (i < n && rc_space((unsigned char)p[i])) i++;
  for (int k = 0; KINDS[k]; k++) {
    if (!rc_at(p, n, i, KINDS[k])) continue;
    int j = i + (int)strlen(KINDS[k]);
    while (j < n && (rc_space((unsigned char)p[j]) || p[j] == '(')) j++;
    if (j >= n || (p[j] != '"' && p[j] != '\'')) continue;
    int a = ++j;
    while (j < n && p[j] != '"' && p[j] != '\'') j++;
    if (j >= n || j == a) continue;
    char *r = malloc(strlen(KINDS[k]) + (size_t)(j - a) + 2);
    if (!r) die("out of memory");
    sprintf(r, "%s:%.*s", KINDS[k], j - a, p + a);
    return r;
  }
  return 0;
}
static char *rc_dup(const char *s) {
  char *d = malloc(strlen(s) + 1);
  if (!d) die("out of memory");
  return strcpy(d, s);
}
static int rc_is_file(const char *path) {
  struct stat st;
  return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}
static char *rc_read(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  char *b = read_all(f, len);
  fclose(f);
  return b;
}
/* 1 when SRC, or a local file it requires, however indirectly, opts out. A
 * path that resolves to no file here is a package's own code, in the C. */
static int rc_nocache(const char *src) {
  char *todo[512]; int ntodo = 0, done = 0, n = 0;
  todo[ntodo++] = rc_dup(src);
  while (done < ntodo) {
    const char *f = todo[done++];
    int seen = 0;
    for (int i = 0; i < done - 1 && !seen; i++) seen = !strcmp(todo[i], f);
    if (seen) continue;
    if (++n > 200) return 1;                 /* a require web this big: just run it */
    size_t len; char *text = rc_read(f, &len);
    if (!text) continue;
    const char *slash = strrchr(f, '/');
    int dirlen = slash ? (slash == f ? 1 : (int)(slash - f)) : 1;
    const char *dir = slash ? f : ".";
    for (size_t a = 0; a < len; ) {
      size_t b = a;
      while (b < len && text[b] != '\n') b++;
      if (rc_nocache_line(text + a, (int)(b - a))) return 1;
      char *req = rc_require(text + a, (int)(b - a));
      /* The shell this mirrors splits the list on blanks, so a path holding
       * one is looked up as its pieces: kept, for the keys to stay the same. */
      for (char *w = req ? strtok(req, " \t\n") : 0; w; w = strtok(0, " \t\n")) {
        const char *colon = strchr(w, ':'), *p = colon ? colon + 1 : w;
        /* a bare `require "x"` searches the load path (test/ in the corpus),
         * not the requiring file's directory */
        int bare = !strncmp(w, "require:", 8) && w[8] != '.';
        char *c = malloc((size_t)dirlen + strlen(p) + 8);
        if (!c) die("out of memory");
        for (int rb = 0; rb < 2; rb++) {
          if (bare) sprintf(c, "test/%s%s", p, rb ? ".rb" : "");
          else sprintf(c, "%.*s/%s%s", dirlen, dir, p, rb ? ".rb" : "");
          if (rc_is_file(c)) { if (ntodo < 512) todo[ntodo++] = rc_dup(c); break; }
        }
        free(c);
      }
      free(req);
      a = b + 1;
    }
    free(text);
  }
  return 0;
}
static int rc_file_hex(const char *path, char hex[65]) {
  size_t len; char *text = rc_read(path, &len);
  if (!text) return 0;
  Sha s; sha_init(&s); sha_add(&s, text, len); sha_hex(&s, hex);
  free(text);
  return 1;
}
/* key SRC CFILE IDENT [SIDECAR...]: 1 and the key, or 0 when not cached. */
static int rc_key(int argc, char **argv, char hex[65]) {
  const char *off = getenv("GATE_CACHE");
  if (argc < 3 || (off && !strcmp(off, "0"))) return 0;
  const char *src = argv[0], *cfile = argv[1], *ident = argv[2];
  if (!rc_is_file(src) || !rc_is_file(cfile)) return 0;
  /* IDENT starts with the fingerprint; one that failed to compute would key
   * every program on its C alone, so no key at all then */
  size_t fp = strcspn(ident, "|");
  if (fp != 64 || strspn(ident, "0123456789abcdef") < 64) return 0;
  if (rc_nocache(src)) return 0;
  Sha s; sha_init(&s); char h[65];
  sha_add(&s, "format 1\n", 9);
  sha_add(&s, ident, strlen(ident)); sha_add(&s, "\n", 1);
  for (int i = 0; i < 2; i++) {
    if (!rc_file_hex(argv[i ? 0 : 1], h)) return 0;
    sha_add(&s, h, 64); sha_add(&s, "\n", 1);
  }
  for (int i = 3; i < argc; i++) {
    if (rc_is_file(argv[i])) {
      /* a name the hashers print escaped has no one spelling: not cached */
      if (strpbrk(argv[i], "\\\n\r") || !rc_file_hex(argv[i], h)) return 0;
      sha_add(&s, h, 64); sha_add(&s, "  ", 2);
    } else sha_add(&s, "absent ", 7);
    sha_add(&s, argv[i], strlen(argv[i])); sha_add(&s, "\n", 1);
  }
  sha_hex(&s, hex);
  return 1;
}
static int rc_write_line(const char *path, const char *line, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  int ok = fwrite(line, 1, len, f) == len && fputc('\n', f) != EOF;
  return fclose(f) == 0 && ok;
}
/* lookup KEY_OUT RESULT_OUT SRC CFILE IDENT [SIDECAR...]: 0 on a stored pass. */
static int rc_lookup(int argc, char **argv) {
  char hex[65], path[4096];
  if (argc < 5 || !rc_key(argc - 2, argv + 2, hex)) return 1;
  if (!rc_write_line(argv[0], hex, 64)) return 1;
  const char *dir = getenv("RESULT_CACHE_DIR");
  if (snprintf(path, sizeof path, "%s/%s", dir && *dir ? dir : "build/result-cache", hex) >= (int)sizeof path) return 1;
  size_t len; char *hit = rc_read(path, &len);
  if (!hit) return 1;
  utimes(path, 0);                           /* used: prune counts from here */
  if (len > 0 && hit[len - 1] == '\n') len--;
  if (memchr(hit, '\n', len) || len < 4 || memcmp(hit, "PASS", 4) || (len > 4 && (hit[4] != '\t' || len == 5))) return 1;
  return rc_write_line(argv[1], hit, len) ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc >= 2 && !strcmp(argv[1], "lookup")) return rc_lookup(argc - 2, argv + 2);
  if (argc >= 2 && !strcmp(argv[1], "key")) {
    char hex[65];
    if (!rc_key(argc - 2, argv + 2, hex)) return 1;
    puts(hex);
    return 0;
  }
  fprintf(stderr, "usage: result_key key SRC CFILE IDENT [SIDECAR]...\n"
                  "       result_key lookup KEY_OUT RESULT_OUT SRC CFILE IDENT [SIDECAR]...\n");
  return 2;
}
