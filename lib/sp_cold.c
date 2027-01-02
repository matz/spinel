/* Cold, out-of-line helpers extracted from spinel_rt.h.
 *
 * Functions that are large and not on any hot path were `static` in
 * spinel_rt.h, so every translation unit that includes the header (every
 * generated program, plus each lib TU) compiled its own copy. Moving them here
 * -- a single TU that includes the full runtime header -- gives one linked copy
 * and shrinks per-TU compile work. spinel_rt.h keeps an `extern` declaration
 * so all callers still resolve. Only functions that call no program-generated
 * static (sp_sym_to_s / sp_sym_intern / ...) can live here, and each includes
 * only the low-level headers its dependencies need -- NOT spinel_rt.h, which
 * is a monolithic definition header meant to be compiled once (into the
 * generated program), so including it here would multiply-define the runtime. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* statx / STATX_BTIME for File.birthtime on Linux */
#endif
#if defined(__APPLE__) && !defined(_DARWIN_UNLIMITED_SELECT)
#define _DARWIN_UNLIMITED_SELECT
#endif
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>   /* sp_sprintf */
#include <unistd.h>
#include "sp_alloc.h"   /* sp_str_alloc / sp_str_set_len / sp_raise_cls */
#include "sp_userdb.h"  /* sp_userdb_user for File.expand_path("~user") */
#include "sp_array.h"   /* sp_StrArray for Dir.glob */
#include "sp_hash.h"    /* sp_StrIntHash for Dir.glob(sort: false) */
#include <dirent.h>
#if defined(_WIN32)
#include <spawn.h>
#endif
#include <fnmatch.h>
#include <sys/ioctl.h>   /* IO#ioctl, and FIONREAD for the FIFO open */
#include <sys/stat.h>
#include <sys/types.h>
#if defined(__linux__)
#include <sys/sysmacros.h> /* major/minor for File::Stat's device components */
#endif
#if defined(__FreeBSD__)
#include <sys/sysctl.h>   /* kern.ps_arg_cache_limit for Process.setproctitle */
#endif
#include <sys/resource.h>   /* getpriority for Process.getpriority */
#include <fcntl.h>      /* AT_FDCWD for statx */
#include <errno.h>
#include "sp_time.h"   /* sp_Time for File.mtime */
#include "sp_io.h"     /* sp_file_directory prototype */
#include "sp_str.h"
#include "sp_string.h"
#include "sp_system.h" /* sp_last_status for backtick */
#include "sp_sched.h"  /* SP_STACK_ASK */
#include "sp_format.h" /* sp_float_to_rational for sp_float_denominator/numerator */
#include <sys/select.h>  /* IO.select and the IO#wait_* readiness family */
#include <poll.h>        /* POLLIN/POLLOUT for the scheduler park behind them */
#include <sys/socket.h> /* SOCK_STREAM / SOCK_DGRAM for Addrinfo */

/* lib/sp_gc.c. Declared here rather than in sp_gc.h: that header is included
   by every generated TU, so adding to it recompiles the whole suite. */
extern int sp_gc_full_runs;
extern int sp_gc_rem_peak;   /* lib/sp_gc.c: high-water mark of the remembered set */

/* printf into a fresh heap string: the error-message and interpolation
   formatter every runtime TU and the generated program call. */
const char*sp_sprintf(const char*fmt,...){char _sp_tmp[256];char*src=_sp_tmp;char*big=NULL;va_list ap;va_start(ap,fmt);int _sp_n=vsnprintf(_sp_tmp,sizeof(_sp_tmp),fmt,ap);va_end(ap);if(_sp_n<0)_sp_n=0;
if(_sp_n>=(int)sizeof(_sp_tmp)){/* result didn't fit the stack temp; re-render at full width into a heap buffer, before sp_str_alloc can collect, so long string interpolations aren't truncated. re-arm the va_list rather than va_copy so the common fast path pays nothing */big=(char*)malloc((size_t)_sp_n+1);if(!big)sp_oom_die();va_start(ap,fmt);vsnprintf(big,(size_t)_sp_n+1,fmt,ap);va_end(ap);src=big;}
char*b=sp_str_alloc((size_t)_sp_n);memcpy(b,src,(size_t)_sp_n);free(big);return b;}

/* Integer#% / Kernel#format "%b"/"%B"/"%o"/"%x"/"%X": non-decimal formatting
   with Ruby's flag, width, precision, and two's-complement-for-negative rules.
   C's printf drops the '+' and ' ' flags on these conversions and has no
   two's-complement form, so none of it can be delegated to libc.

   fmt_binary_emit does the part after the digits: the precision, the sign
   or the "..", the '#' prefix and the width. `digits` is the body: for a
   two's-complement value (`twos`) the digits that differ from the infinite
   run of sign digits plus one leading sign digit, else the magnitude (empty
   for 0). It writes at most osz bytes and answers how many it wrote, or a
   negative error code on overflow/allocation failure (-1 for width overflow,
   -2 for precision/body-size overflow). */
static int fmt_binary_emit(const char *spec, size_t sl, char conv, int neg, int nonzero,
                           const char *digits0, int dn0, char *out, size_t osz) {
  int base = (conv == 'd' || conv == 'i') ? 10 : (conv == 'o') ? 8 : (conv == 'x' || conv == 'X') ? 16 : 2;
  int upper = (conv == 'X' || conv == 'B');
  char topd = (char)(base == 8 ? '7' : base == 2 ? '1' : (upper ? 'F' : 'f'));
  /* parse "%<flags><width>.<prec>b" out of spec[0..sl-1] (spec[sl-1] == conv) */
  int f_minus = 0, f_plus = 0, f_space = 0, f_hash = 0, f_zero = 0;
  size_t i = 1;
  for (; i < sl; i++) {
    if (spec[i] == '-') f_minus = 1;
    else if (spec[i] == '+') f_plus = 1;
    else if (spec[i] == ' ') f_space = 1;
    else if (spec[i] == '#') f_hash = 1;
    else if (spec[i] == '0') f_zero = 1;
    else break;
  }
  int width = 0;
  for (; i < sl && spec[i] >= '0' && spec[i] <= '9'; i++) {
    int d = spec[i] - '0';
    if (width > (INT_MAX - d) / 10) return -1;
    width = (width * 10) + d;
  }
  int prec = -1;
  if (i < sl && spec[i] == '.') {
    i++; prec = 0;
    for (; i < sl && spec[i] >= '0' && spec[i] <= '9'; i++) {
      int d = spec[i] - '0';
      if (prec > (INT_MAX - d) / 10) return -2;
      prec = (prec * 10) + d;
    }
  }
  int twos = neg && !f_plus && !f_space && base != 10;
  /* precision: minimum digit count. The ".." body counts as 2 toward it and pads
     with sign digits; signed magnitude pads with 0. */
  int t2 = 0;
  char padc = twos ? topd : '0';
  if (prec >= 0) {
    int target = twos ? (prec - 2) : prec;
    if (target > dn0) t2 = target - dn0;
    f_zero = 0;  /* precision disables 0-flag for integer conversions */
  }
  /* octal's alternate form has no letter: it just guarantees a leading 0, so
     it adds nothing to a body that already starts with one (and nothing at
     all to the two's-complement form, where a 0 would misread) */
  int oct_zero = 0;
  char sign = twos ? 0 : (neg ? '-' : (f_plus ? '+' : (f_space ? ' ' : 0)));
  char prefix0 = 0, prefix1 = 0;
  if (f_hash && base == 8) {
    if (!twos) {
      if (dn0 == 0 && t2 == 0) oct_zero = 1;
      else if ((t2 ? padc : digits0[0]) != '0') prefix0 = '0';
    }
  }
  else if (f_hash && nonzero && base != 10) {
    prefix0 = '0';
    prefix1 = (base == 2) ? (upper ? 'B' : 'b') : (upper ? 'X' : 'x');
  }
  int head = (sign ? 1 : 0) + (prefix0 ? (prefix1 ? 2 : 1) : 0) + (twos ? 2 : 0);
  size_t bn_u = (size_t)head + (size_t)t2 + (size_t)dn0 + (size_t)oct_zero;
  if (bn_u > (size_t)INT_MAX) return -2;
  int bn = (int)bn_u;
  char body_sb[128];
  char *body = (bn_u < sizeof(body_sb)) ? body_sb : (char *)malloc(bn_u + 1);
  if (!body) return -2;
  int b = 0;
  if (sign) body[b++] = sign;
  if (prefix0) { body[b++] = prefix0; if (prefix1) body[b++] = prefix1; }
  if (twos) { body[b++] = '.'; body[b++] = '.'; }
  if (t2 > 0) { memset(body + b, padc, (size_t)t2); b += t2; }
  if (dn0 > 0) { memcpy(body + b, digits0, (size_t)dn0); b += dn0; }
  if (oct_zero) body[b++] = '0';

  int o = 0;
  int pad = width - bn;
  int cap = (osz > (size_t)INT_MAX) ? INT_MAX : (int)osz;
  if (pad > 0 && !f_minus && f_zero) {
    /* zero-pad: emit sign/prefix/".." first, then fill, then the rest. A two's-
       complement body fills with the sign digit; signed magnitude with 0. */
    char fillc = twos ? topd : '0';
    int n1 = head < cap - o ? head : cap - o;
    if (n1 > 0) { memcpy(out + o, body, (size_t)n1); o += n1; }
    int n2 = pad < cap - o ? pad : cap - o;
    if (n2 > 0) { memset(out + o, fillc, (size_t)n2); o += n2; }
    int rem = bn - head;
    int n3 = rem < cap - o ? rem : cap - o;
    if (n3 > 0) { memcpy(out + o, body + head, (size_t)n3); o += n3; }
  }
  else {
    if (pad > 0 && !f_minus) {
      int np = pad < cap - o ? pad : cap - o;
      if (np > 0) { memset(out + o, ' ', (size_t)np); o += np; }
    }
    int nb = bn < cap - o ? bn : cap - o;
    if (nb > 0) { memcpy(out + o, body, (size_t)nb); o += nb; }
    if (pad > 0 && f_minus) {
      int np = pad < cap - o ? pad : cap - o;
      if (np > 0) { memset(out + o, ' ', (size_t)np); o += np; }
    }
  }
  if (body != body_sb) free(body);
  return o;
}

int sp_fmt_binary(const char *spec, size_t sl, char conv, long long val,
                  char *out, size_t osz) {
  unsigned shift = (conv == 'o') ? 3u : (conv == 'x' || conv == 'X') ? 4u : 1u;
  unsigned mask = (1u << shift) - 1u;
  int upper = (conv == 'X' || conv == 'B');
  const char *dtab = upper ? "0123456789ABCDEF" : "0123456789abcdef";
  char topd = dtab[mask];
  int f_plus = 0, f_space = 0;
  for (size_t i = 1; i < sl; i++) {
    if (spec[i] == '+') f_plus = 1;
    else if (spec[i] == ' ') f_space = 1;
    else if (spec[i] != '-' && spec[i] != '#' && spec[i] != '0') break;
  }
  int neg = val < 0;
  /* Ruby shows the two's-complement ".." body only for a negative value with no
     sign flag; a + or space flag switches to signed magnitude ("-101"). */
  int twos = neg && !f_plus && !f_space;
  char digits[80]; int dn = 0;
  if (twos) {
    /* the digits that differ from the infinite run of sign digits, plus one
       leading sign digit: -255 in base 16 is "..f01" */
    char t[72]; int tn = 0;
    unsigned long long u = (unsigned long long)val;
    unsigned long long hi_ones = ~0ULL << ((sizeof(unsigned long long) * 8) - shift);
    while (u != ~0ULL && tn < (int)sizeof t) {
      t[tn++] = dtab[u & mask];
      u = (u >> shift) | hi_ones;
    }
    digits[dn++] = topd;
    while (tn) digits[dn++] = t[--tn];
  }
  else {
    /* signed magnitude: |val| in the base. 0 has no significant digits. */
    unsigned long long mag = neg ? (unsigned long long)(-(val + 1)) + 1 : (unsigned long long)val;
    char t[72]; int tn = 0;
    while (mag) {
      t[tn++] = dtab[mag & mask];
      mag >>= shift;
    }
    while (tn) digits[dn++] = t[--tn];
  }
  /* 0 has no significant digits: a single '0' only where the precision is
     not 0 */
  if (dn == 0) {
    int prec0 = 0;
    for (size_t i = 1; i < sl; i++) if (spec[i] == '.') { prec0 = 1; for (size_t j = i + 1; j < sl && spec[j] >= '0' && spec[j] <= '9'; j++) if (spec[j] != '0') prec0 = 0; break; }
    if (!prec0) digits[dn++] = '0';
  }
  return fmt_binary_emit(spec, sl, conv, neg, val != 0, digits, dn, out, osz);
}

/* The same for a Bignum, `mag` its digits in the base with a leading '-'
   for a negative one (sp_bigint_to_s_base). A negative one with no sign
   flag shows its two's complement: the magnitude's digits complemented
   and one added, over one more digit than the magnitude has, then the run
   of leading sign digits taken down to one ("%o" % -(3 << 62) is
   "..76400000000000000000000"). Done on the digits, so no digit straddles
   a word of the number (mruby b9aa4d679). */
int sp_fmt_binary_big(const char *spec, size_t sl, char conv, const char *mag,
                      char *out, size_t osz) {
  int base = (conv == 'd' || conv == 'i') ? 10 : (conv == 'o') ? 8 : (conv == 'x' || conv == 'X') ? 16 : 2;
  int upper = (conv == 'X' || conv == 'B');
  char topd = (char)(base == 8 ? '7' : base == 2 ? '1' : (upper ? 'F' : 'f'));
  int neg = mag[0] == '-';
  if (neg) mag++;
  int f_plus = 0, f_space = 0;
  for (size_t i = 1; i < sl; i++) {
    if (spec[i] == '+') f_plus = 1;
    else if (spec[i] == ' ') f_space = 1;
    else if (spec[i] != '-' && spec[i] != '#' && spec[i] != '0') break;
  }
  int twos = neg && !f_plus && !f_space && base != 10;
  size_t ml_u = strlen(mag);
  if (ml_u > (size_t)(INT_MAX - 2)) return -2;
  int ml = (int)ml_u;
  char *d = (char *)malloc(ml_u + 2);
  if (!d) return -2;
  int dn = 0;
  #define FB_VAL(ch) ((ch) >= 'a' ? (ch) - 'a' + 10 : (ch) >= 'A' ? (ch) - 'A' + 10 : (ch) - '0')
  #define FB_DIG(v) ((char)((v) < 10 ? '0' + (v) : (upper ? 'A' : 'a') + ((v) - 10)))
  if (twos) {
    /* base^(ml+1) - |n|: complement each digit of the magnitude padded
       with one leading 0, then add one */
    int n = ml + 1;
    for (int k = 0; k < n; k++) d[k] = (char)(base - 1 - (k == 0 ? 0 : FB_VAL(mag[k - 1])));
    for (int k = n - 1; k >= 0; k--) {
      if (d[k] == base - 1) { d[k] = 0; continue; }
      d[k]++;
      break;
    }
    int lead = 0;
    while (lead + 1 < n && d[lead] == base - 1 && d[lead + 1] == base - 1) lead++;
    for (int k = lead; k < n; k++) d[dn++] = FB_DIG(d[k]);
  }
  else {
    for (int k = 0; k < ml; k++) d[dn++] = FB_DIG(FB_VAL(mag[k]));
  }
  #undef FB_VAL
  #undef FB_DIG
  (void)topd;
  int o = fmt_binary_emit(spec, sl, conv, neg, 1, d, dn, out, osz);
  free(d);
  return o;
}

/* "~name" at the start of p: the home of that user from the passwd database,
   as CRuby expands it, with *rest at the path after the name; ArgumentError
   for a user it has not. NULL when p is not of that form ("~", "~/x", a
   name with no tilde). Windows has no passwd database: NULL there. */
static char *sp_file_tilde_home(const char *p, const char **rest) {
#if defined(_WIN32)
  (void)p; (void)rest;
  return NULL;
#else
  if (p[0] != '~' || p[1] == '\0' || p[1] == '/') return NULL;
  size_t n = strcspn(p + 1, "/");
  char user[256];
  size_t m = n < sizeof user ? n : sizeof user - 1;
  memcpy(user, p + 1, m);
  user[m] = 0;
  struct passwd pw;
  char *buf = sp_userdb_user(user, &pw);
  if (!buf) sp_raise_cls("ArgumentError", sp_sprintf("user %s doesn't exist", user));
  *rest = p + 1 + n;
  char *home = strdup(pw.pw_dir ? pw.pw_dir : "");
  free(buf);
  if (!home) sp_oom_die();
  return home;
#endif
}

/* The path helpers keep no PATH_MAX-sized array on the C stack. getcwd
   into a fresh malloc'd buffer, "" when it fails. */
static char *sp_file_getcwd(void) {
  char *buf = (char *)malloc(4096);
  if (!buf) sp_oom_die();
  if (!getcwd(buf, 4096)) buf[0] = 0;
  return buf;
}
/* parts[0..n-1], the NULLs left out, joined into a fresh malloc'd string */
static char *sp_file_path_cat(const char *const *parts, int n) {
  size_t len = 0, o = 0;
  for (int i = 0; i < n; i++) if (parts[i]) len += strlen(parts[i]);
  char *s = (char *)malloc(len + 1);
  if (!s) sp_oom_die();
  for (int i = 0; i < n; i++) {
    if (!parts[i]) continue;
    size_t l = strlen(parts[i]);
    memcpy(s + o, parts[i], l);
    o += l;
  }
  s[o] = 0;
  return s;
}
#if defined(_WIN32)
/* a malloc'd copy of s with its backslashes as slashes; NULL for NULL */
static char *sp_file_slashes(const char *s) {
  if (!s) return NULL;
  const char *parts[1] = { s };
  char *t = sp_file_path_cat(parts, 1);
  for (char *c = t; *c; c++) if (*c == '\\') *c = '/';
  return t;
}
#endif

/* A path made from binary text that is not ASCII is binary text, as CRuby's:
   without the label, == with the same bytes answers false. */
static int sp_path_is_bytes(const char *s) { return s && sp_str_is_binary(s) && !sp_str_ascii_only(s); }
static const char *sp_path_label(const char *r, int bytes) {
  if (bytes && r && !sp_str_is_binary(r) && !sp_str_ascii_only(r)) sp_str_mark_binary((char *)r);
  return r;
}

/* A part of a path has the encoding of the path, an ASCII part's too. */
static const char *sp_path_part(const char *r, int enc) { return enc == SP_STR_UTF8 ? r : sp_str_apply_encoding(r, enc); }

/* File.expand_path(path[, base]): absolute, `.`/`..`/`//`-normalized path.
   Depends only on sp_alloc.h + libc; no program-generated symbols.
   File.absolute_path (tilde 0) keeps a leading "~" as a name. */
static const char *sp_file_expand_path_tilde(const char *path, const char *base, int tilde) { sp_file_path_nil(path);
#if defined(_WIN32)
  const char *home = getenv("HOME");
  /* Windows: a backslash separates too, and the answer spells it as a
     slash, as CRuby's does; the home is %USERPROFILE% when HOME is unset.
     Nothing below raises on Windows, so the copies are freed at the end. */
  if (!home) home = getenv("USERPROFILE");
  char *hbuf = sp_file_slashes(home), *pbuf = sp_file_slashes(path), *bbuf = sp_file_slashes(base);
  if (hbuf) home = hbuf;
  if (pbuf) path = pbuf;
  if (bbuf) base = bbuf;
  if (!path) path = "";
#else
  if (!path) path = "";
  char *hbuf = tilde && ((path[0] == '~' && (!path[1] || path[1] == '/')) ||
                         (base && base[0] == '~' && (!base[1] || base[1] == '/'))) ? sp_env_dup("HOME") : NULL;
  const char *home = hbuf;
#endif
  if (!home) home = "";
#if defined(_WIN32)
  /* "C:x" starts at the base when the base is on drive C, else at the
     working directory of drive C, as in CRuby */
  if (sp_file_path_drive_rel(path)) {
    const char *from = NULL;
    if (base && base[0]) {
      const char *b = sp_file_expand_path_tilde(base, NULL, tilde);
      if (sp_file_path_root_len(b) == 3 && (b[0] | 32) == (path[0] | 32)) from = b;
    }
    char *dcwd = from ? NULL : sp_w32_drive_cwd(path[0]);
    char root[4] = { path[0], ':', '/', 0 };
    const char *r = sp_file_expand_path_tilde(path + 2, from ? from : dcwd ? dcwd : root, 0);
    free(dcwd); free(hbuf); free(pbuf); free(bbuf);
    return r;
  }
#endif

  /* raw, the path made absolute before it is normalized, is the parts
     joined. A ~user is looked up, and may raise, before anything is
     allocated. */
  const char *parts[5] = { NULL, NULL, NULL, NULL, NULL };
  char *cwd = NULL;
  const char *urest;
  char *uhome = tilde ? sp_file_tilde_home(path, &urest) : NULL;   /* (malloc'd; the base's below) */
  if (uhome) {   /* ~user */
    parts[0] = uhome; parts[1] = urest;
  }
  else if (tilde && path[0] == '~' && (path[1] == '\0' || path[1] == '/')) {
    parts[0] = home; parts[1] = path + 1;
  }
#if defined(_WIN32)
  else if (sp_file_path_root_len(path)) {   /* "/", a drive's "C:/" or a share's "//server/share/" */
#else
  else if (path[0] == '/') {
#endif
    parts[0] = path;
  }
  else {
    if (base && base[0]) {
      const char *brest;
      if (tilde) uhome = sp_file_tilde_home(base, &brest);
      if (uhome) {   /* ~user */
        parts[0] = uhome; parts[1] = brest;
      }
      else if (tilde && base[0] == '~' && (base[1] == '\0' || base[1] == '/')) {
        parts[0] = home; parts[1] = base + 1;
      }
#if defined(_WIN32)
      else if (sp_file_path_root_len(base)) {
#else
      else if (base[0] == '/') {
#endif
        parts[0] = base;
      }
      else {
        cwd = sp_file_getcwd();
        parts[0] = cwd; parts[1] = "/"; parts[2] = base;
      }
    }
    else {
      cwd = sp_file_getcwd();
      parts[0] = cwd;
    }
    parts[3] = "/"; parts[4] = path;
  }
  char *raw = sp_file_path_cat(parts, 5);
  free(cwd);
  free(uhome);
#if !defined(_WIN32)
  free(hbuf);
#endif

#if defined(_WIN32)
  /* "/x" is the current drive's (or share's): Windows has no root above
     them. A path "/x" with a base on a drive or a share is on that one, as
     in CRuby: a drive's path with no root ("D:base") names its drive too. */
  if (raw[0] == '/' && raw[1] != '/') {
    int own = path[0] == '/' && base && (sp_file_path_root_len(base) > 1 || sp_file_path_drive_rel(base));
    char *drv = own ? NULL : sp_file_getcwd();
    const char *from = own ? base : drv;
    size_t rn = sp_file_path_root_len(from), k = 0;
    if (sp_file_path_drive_rel(from)) k = 2;   /* "D:" */
    else if (rn > 1) k = rn - (SP_FILE_PATH_SEP(from[rn - 1]) ? 1 : 0);   /* "C:", "//server/share" */
    if (k) {
      size_t rl = strlen(raw);
      char *t = (char *)malloc(k + rl + 1);
      if (!t) sp_oom_die();
      memcpy(t, from, k);
      memcpy(t + k, raw, rl + 1);
      free(raw);
      raw = t;
    }
    free(drv);
  }
#endif

  /* Normalize: walk segments, collapsing `.`/`..`/`//`. A `..` cuts the
     output back to where the last kept segment began: its '/', or the
     root's end. */
  size_t rawlen = strlen(raw);
  char *out = sp_str_alloc(rawlen + 2);   /* (+1: the separator after a share's root that raw leaves out) */
  size_t olen = 0;
#if defined(_WIN32)
  /* a drive's root ("C:/") or a share's ("//server/share/") as it is,
     then the segments */
  size_t rootn = sp_file_path_root_len(raw);
  int share = rootn > 2 && raw[0] == '/' && raw[1] == '/';
  if (rootn > 1) { olen = rootn - (raw[rootn - 1] == '/' ? 1 : 0); memcpy(out, raw, olen); }
  out[olen++] = '/';
  const char *p = raw + rootn;
#else
  out[olen++] = '/';
  const char *p = raw;
#endif
  size_t root_end = olen;
  while (*p) {
    if (*p == '/') { p++; continue; }
    const char *q = p;
    while (*q && *q != '/') q++;
    size_t slen = (size_t)(q - p);
    if (slen == 1 && p[0] == '.') {
      /* current dir -- skip */
    }
    else if (slen == 2 && p[0] == '.' && p[1] == '.') {
      while (olen > root_end && out[olen - 1] != '/') olen--;
      if (olen > root_end) olen--;
    }
    else {
      if (olen > root_end) out[olen++] = '/';
      memcpy(out + olen, p, slen);
      olen += slen;
    }
    p = q;
  }
#if defined(_WIN32)
  if (share && olen == root_end) olen--;   /* a share's root alone is "//server/share" */
#endif
  out[olen] = 0;
  sp_str_set_len(out, olen);
  free(raw);
#if defined(_WIN32)
  free(hbuf); free(pbuf); free(bbuf);
#endif
  return out;
}
const char *sp_file_expand_path(const char *path, const char *base) { int bytes = sp_path_is_bytes(path) || sp_path_is_bytes(base); return sp_path_label(sp_file_expand_path_tilde(path, base, 1), bytes); }
const char *sp_file_absolute_path(const char *path, const char *base) { int bytes = sp_path_is_bytes(path) || sp_path_is_bytes(base); return sp_path_label(sp_file_expand_path_tilde(path, base, 0), bytes); }

/* File.readlink(path): the symlink target as a fresh spinel string (#3005) */
const char *sp_file_readlink(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  char *buf = (char *)malloc(4096);
  if (!buf) sp_oom_die();
  ssize_t n = readlink(path ? path : "", buf, 4096 - 1);
  if (n < 0) {
    int e = errno;
    free(buf);
    errno = e;
    sp_file_raise_errno("rb_readlink", path ? path : "");
    return "";
  }
  char *out = sp_str_alloc((size_t)n + 1);
  memcpy(out, buf, (size_t)n);
  free(buf);
  out[n] = 0;
  sp_str_set_len(out, (size_t)n);
  if (sp_enc_default_ext_bin) sp_str_mark_binary(out);
  return out;
}

/* ---- String#to_c parse + Dir.glob (cold; moved from spinel_rt.h) ---- */

/* `exception: false` asks Kernel#Complex / #Rational for nil rather than a
   raise on an unparseable String. The parsers below set this instead of
   raising while it is on; the caller reads it back and answers nil (#3893). */
SP_TLS sp_bool sp_convert_soft = 0;
SP_TLS sp_bool sp_convert_failed = 0;
/* A rational-syntax denominator written as digits that reads zero raises
   ZeroDivisionError, as CRuby's does, with `exception: false` too. The raise
   leaves the parse before its caller clears sp_convert_soft, so it is
   cleared here first. */
static void sp_str_to_c_zero_den(const char *dp, double d) {
  if (d == 0.0 && *dp >= '0' && *dp <= '9') {
    sp_convert_soft = 0;
    sp_raise_cls("ZeroDivisionError", "divided by 0");
  }
}
/* A run of digits, a single '_' allowed between two of them ("1_000"). */
static const char *sp_c_digits(const char *q) {
  while (*q >= '0' && *q <= '9') { q++; if (*q == '_' && q[1] >= '0' && q[1] <= '9') q++; }
  return q;
}
/* One number of a Complex string, by Ruby's syntax: digits, a fraction
   (".5" too) and an exponent. strtod also reads "nan", "inf", "infinity",
   hex ("0x10") and a trailing "." ("1."), none of which Ruby's Complex()
   takes: the number ends where Ruby's would. */
static double sp_c_num(const char *p, char **end) {
  const char *q = p;
  if (*q == '+' || *q == '-') q++;
  const char *d = q;
  q = sp_c_digits(q);
  if (*q == '.' && q[1] >= '0' && q[1] <= '9') q = sp_c_digits(q + 1);
  else if (q == d) { *end = (char *)p; return 0.0; }
  if (*q == 'e' || *q == 'E') {
    const char *e = q + 1;
    if (*e == '+' || *e == '-') e++;
    if (*e >= '0' && *e <= '9') q = sp_c_digits(e);
  }
  size_t n = (size_t)(q - p), k = 0;
  char sb[64], *buf = n < sizeof sb ? sb : (char *)malloc(n + 1);
  if (!buf) { sp_convert_soft = 0; sp_raise_cls("NoMemoryError", "failed to allocate memory"); }
  for (const char *c = p; c < q; c++) if (*c != '_') buf[k++] = *c;
  buf[k] = '\0';
  double v = strtod(buf, NULL);
  if (buf != sb) free(buf);
  *end = (char *)q;
  return v;
}
/* A part the parse read as a Float ("1.0", "2e3") or as a Rational ("1/2",
   which a Complex keeps in its Float slot, as Complex(Rational(1, 2), 0)
   does): the part-kind flag the Complex carries, so "1.0+2i".to_c is
   (1.0+2i) and eql? to Complex(1.0, 2). */
static int sp_c_num_is_f(const char *p, const char *end) {
  for (; p < end; p++) if (*p == '.' || *p == 'e' || *p == 'E') return 1;
  return 0;
}
/* A parsed part as a Complex part: a Float, an Integer, or ("n/d" of two
   Integers) a Rational; bits are the part's F and R flags */
static sp_Complex sp_c_part(sp_Complex c, int im, double v, double den, int is_f) {
  sp_Complex z;
  if (is_f) z = sp_complex_new(im ? 0.0 : (den ? v / den : v), im ? (den ? v / den : v) : 0.0, im ? SP_CPLX_IM_F : SP_CPLX_RE_F);
  else if (den) {
    if (!(fabs(v) < 9223372036854775808.0 && fabs(den) < 9223372036854775808.0)) sp_raise_cls("RangeError", "Rational out of sp_int range");
    sp_Rational q = sp_rational_new((sp_int)v, (sp_int)den), z0 = { 0, 1 };
    z = im ? sp_complex_q(z0, q, SP_CPLX_IM_R) : sp_complex_q(q, z0, SP_CPLX_RE_R);
  }
  else z = sp_complex_new(im ? 0.0 : v, im ? v : 0.0, 0);
  if (im) { c.im = z.im; c.im_den = z.im_den; c.fl = (unsigned char)((c.fl & (SP_CPLX_RE_F | SP_CPLX_RE_R)) | (z.fl & (SP_CPLX_IM_F | SP_CPLX_IM_R))); }
  else { c.re = z.re; c.re_den = z.re_den; c.fl = (unsigned char)((c.fl & (SP_CPLX_IM_F | SP_CPLX_IM_R)) | (z.fl & (SP_CPLX_RE_F | SP_CPLX_RE_R))); }
  return c;
}
/* An imaginary unit: i or j, in either case */
static int sp_c_unit(char ch) { return ch == 'i' || ch == 'I' || ch == 'j' || ch == 'J'; }
static sp_Complex sp_str_to_c_impl(const char *s, int strict) {
  /* (Kernel#Complex names an embedded NUL, as CRuby does) */
  if (s && strict && strlen(s) != sp_str_byte_len(s)) {
    if (sp_convert_soft) { sp_convert_failed = 1; return sp_complex_new(0.0, 0.0, 0); }
    sp_raise_cls("ArgumentError", "string contains null byte");
  }
  sp_Complex c = sp_complex_ii(0, 0);
  int parsed = 0;
  const char *fin = s;   /* first byte NOT consumed by the parse */
  if (s) {
    const char *p = s;
    /* leading whitespace of any kind, as strtod skipped it; none between
       the parts ("1 2i" is invalid) */
    while (*p == ' ' || (*p >= '\t' && *p <= '\r')) p++;
    char *end = NULL;
    double a = sp_c_num(p, &end);
    if (end != p) {
      parsed = 1;
      /* rational-syntax component "n/d" */
      double ad = 0;
      if (*end == '/') { const char *dp = end + 1; char *de = NULL; double d = sp_c_num(dp, &de); if (de != dp) { sp_str_to_c_zero_den(dp, d); ad = d; end = de; } }
      int af = sp_c_num_is_f(p, end);
      if (sp_c_unit(*end)) { c = sp_c_part(c, 1, a, ad, af); fin = end + 1; }
      /* "79@4": a magnitude and an angle */
      else if (*end == '@') {
        const char *q = end + 1;
        double g = sp_c_num(q, &end);
        if (end == q) { c = sp_c_part(c, 0, a, ad, af); fin = q - 1; }
        else {
          if (*end == '/') { const char *dp = end + 1; char *de = NULL; double d = sp_c_num(dp, &de); if (de != dp) { sp_str_to_c_zero_den(dp, d); g /= d; end = de; } }
          if (g == 0.0 || a == 0.0) c = sp_c_part(sp_c_part(c, 0, a, ad, af), 1, 0.0, 0, 1);
          else c = sp_complex_polar(ad ? a / ad : a, g, af || ad);
          fin = end;
        }
      }
      else {
        c = sp_c_part(c, 0, a, ad, af);
        const char *q = end;
        double b2 = (*q == '+' || *q == '-') ? sp_c_num(q, &end) : 0.0;
        if (end != q) {
          double bd = 0;
          if (*end == '/') { const char *dp = end + 1; char *de = NULL; double d = sp_c_num(dp, &de); if (de != dp) { sp_str_to_c_zero_den(dp, d); bd = d; end = de; } }
          if (sp_c_unit(*end)) { c = sp_c_part(c, 1, b2, bd, sp_c_num_is_f(q, end)); fin = end + 1; }
          else fin = q;   /* an imaginary number without the 'i' suffix ("1+2") is invalid */
        }
        else if ((*q == '+' || *q == '-') && sp_c_unit(q[1])) { c = sp_c_part(c, 1, (*q == '-') ? -1.0 : 1.0, 0, 0); fin = q + 2; }
        else fin = q;        /* "1+" and other incomplete forms leave the operator unconsumed */
      }
    }
    else if (sp_c_unit(*p)) { c = sp_complex_ii(0, 1); parsed = 1; fin = p + 1; }
    else if ((*p == '+' || *p == '-') && sp_c_unit(p[1])) { c = sp_complex_ii(0, (*p == '-') ? -1 : 1); parsed = 1; fin = p + 2; }
  }
  /* Kernel#Complex(str) must consume the whole string (only trailing
     whitespace allowed): an incomplete form like "1+" is invalid, not silently
     (1+0i) (#2617). String#to_c does the opposite -- it reads a leading
     complex and ignores the rest, and answers (0+0i) when nothing parses.
     String#to_r has had that pair (sp_str_to_r / sp_str_to_r_strict) all
     along; to_c had only the strict half, and #to_c was pointed at it, so
     `"abc".to_c` raised where CRuby answers (0+0i). */
  if (parsed && strict) { while (*fin == ' ' || (*fin >= '\t' && *fin <= '\r')) fin++; if (*fin != '\0') parsed = 0; }
  if (!s && strict) {
    if (sp_convert_soft) { sp_convert_failed = 1; return sp_complex_new(0.0, 0.0, 0); }
    sp_raise_cls("TypeError", "can't convert nil into Complex");
  }
  if (!parsed) {
    if (!strict) return sp_complex_new(0.0, 0.0, 0);
    if (sp_convert_soft) { sp_convert_failed = 1; return sp_complex_new(0.0, 0.0, 0); }
    sp_raise_cls("ArgumentError", sp_sprintf("invalid value for convert(): %s", sp_str_inspect(s ? s : "")));
  }
  return c;
}
/* String#to_c: a leading complex, the rest ignored, (0+0i) when none. */
sp_Complex sp_str_to_c(const char *s) { return sp_str_to_c_impl(s, 0); }
/* Kernel#Complex(String): the whole string or an ArgumentError. */
sp_Complex sp_str_to_c_strict(const char *s) { return sp_str_to_c_impl(s, 1); }

/* FNM_DOTMATCH mode for the walk below: hidden entries (and ".") match a
   non-dot pattern; ".." never does, as CRuby's glob. Set by the _dot wrapper. */
static int sp_glob_dotmatch = 0;
static int sp_glob_flags = 0;   /* the FNM_NOESCAPE of the running glob */
/* A glob walk holds open directories and brace buffers (as File.fnmatch's
   FNM_EXTGLOB holds the latter), so the matcher's ArgumentError waits until
   they are let go: under sp_glob_defer
   it sets sp_glob_bad and fails the match, the walk stops, and
   sp_glob_finish raises. */
static int sp_glob_defer = 0, sp_glob_bad = 0;

int sp_fnmatch1(const char *pat, const char *str) {
  while (*pat) {
    if (*pat == '*') {
      pat++;
      if (!*pat) return 1;
      while (*str) { if (sp_fnmatch1(pat, str)) return 1; str++; }
      return sp_fnmatch1(pat, str);
    }
else if (*pat == '?') {
      if (!*str) return 0;
      pat++; str++;
    }
else {
      if (*pat != *str) return 0;
      pat++; str++;
    }
  }
  return *str == 0;
}

/* File.fnmatch, by CRuby's rules rather than the system fnmatch's. The flags
   are CRuby's values (File::FNM_NOESCAPE 1, FNM_PATHNAME 2, FNM_DOTMATCH 4,
   FNM_CASEFOLD 8, FNM_EXTGLOB 16). With no flags a wildcard crosses "/", and
   only a period that starts the whole string has to be matched by one in
   the pattern; FNM_PATHNAME keeps wildcards inside one component, holds
   every component's leading period to that rule, and lets "**" + "/" match
   any number of directories. Case folding is ASCII only, as CRuby's
   rb_enc_toupper is. A character is one valid UTF-8 sequence, so "?" takes
   "é" whole; an invalid byte is a character of its own, which a range
   refuses with ArgumentError, as CRuby's does. */
/* The length of the character at s: a valid UTF-8 sequence whole, any
   other byte (a stray continuation, an overlong or surrogate form, a lead
   byte past U+10FFFF) alone, as CRuby's precise length counts it. Answers a
   negative length for such a byte, which never matches literally. */
static int sp_fnm_clen_v(const char *s, int *valid) {
  const unsigned char *u = (const unsigned char *)s;
  int n = u[0] < 0x80 ? 1 : (u[0] >= 0xc2 && u[0] <= 0xdf) ? 2 : (u[0] >= 0xe0 && u[0] <= 0xef) ? 3 :
          (u[0] >= 0xf0 && u[0] <= 0xf4) ? 4 : 0;
  int ok = n > 0;
  for (int i = 1; ok && i < n; i++) if ((u[i] & 0xc0) != 0x80) ok = 0;
  if (ok && n == 3 && ((u[0] == 0xe0 && u[1] < 0xa0) || (u[0] == 0xed && u[1] >= 0xa0))) ok = 0;
  if (ok && n == 4 && ((u[0] == 0xf0 && u[1] < 0x90) || (u[0] == 0xf4 && u[1] >= 0x90))) ok = 0;
  if (valid) *valid = ok;
  return ok ? n : 1;
}
static int sp_fnm_clen(const char *s) { return sp_fnm_clen_v(s, NULL); }
static unsigned int sp_fnm_code(const char *s, int nocase) {
  unsigned char c = (unsigned char)*s;
  int n = sp_fnm_clen(s);
  unsigned int cp = n == 1 ? c : n == 2 ? (c & 0x1f) : n == 3 ? (c & 0x0f) : (c & 0x07);
  for (int i = 1; i < n; i++) cp = (cp << 6) | ((unsigned char)s[i] & 0x3f);
  if (nocase && cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
  return cp;
}
/* "[...]" against the character at s; p is past the "[". Answers the pattern
   past the "]" on a match, NULL otherwise or when the class never closes. */
static const char *sp_fnm_bracket(const char *p, const char *s, int flags) {
  const int nocase = flags & SP_FNM_CASEFOLD, escape = !(flags & SP_FNM_NOESCAPE);
  int ok = 0, neg = 0;
  if (*p == '!' || *p == '^') { neg = 1; p++; }
  int sv = 0;
  (void)sp_fnm_clen_v(s, &sv);
  unsigned int c = sp_fnm_code(s, nocase);
  while (*p != ']') {
    const char *t1 = p;
    if (escape && *t1 == '\\') t1++;
    if (!*t1) return NULL;
    p = t1 + sp_fnm_clen(t1);
    if (!*p) return NULL;
    if (p[0] == '-' && p[1] != ']') {
      const char *t2 = p + 1;
      if (escape && *t2 == '\\') t2++;
      if (!*t2) return NULL;
      p = t2 + sp_fnm_clen(t2);
      if (ok) continue;
      /* an endpoint is a match whatever the order, as CRuby's byte compare
         makes it: "[z-a]" takes "z" */
      int l1 = sp_fnm_clen(t1), l2 = sp_fnm_clen(t2);
      if (strncmp(t1, s, (size_t)l1) == 0 || strncmp(t2, s, (size_t)l2) == 0) { ok = 1; continue; }
      /* a range reads the character as a code point, which an invalid
         byte has none of: CRuby's ArgumentError */
      if (!sv) {
        if (sp_glob_defer) { sp_glob_bad = 1; return NULL; }
        sp_raise_cls("ArgumentError", (&("\xff" "invalid byte sequence in UTF-8")[1]));
      }
      if (c >= sp_fnm_code(t1, nocase) && c <= sp_fnm_code(t2, nocase)) ok = 1;
    }
    else if (!ok) {
      int l1 = sp_fnm_clen(t1);
      if (strncmp(t1, s, (size_t)l1) == 0) ok = 1;
      /* CRuby folds a lone member against the character AFTER it (p, not
         t1), so under FNM_CASEFOLD "[ab]" takes "B" and not "A", and "[a]"
         takes neither; kept as CRuby answers it */
      else if (nocase && sv && c == sp_fnm_code(p, 1)) ok = 1;
    }
  }
  return ok == neg ? NULL : p + 1;
}
/* One component (or, without FNM_PATHNAME, the whole string): CRuby's
   fnmatch_helper. Leaves *pcur/*scur where the match stopped. */
static int sp_fnm_helper(const char **pcur, const char **scur, int flags) {
  const int period = !(flags & SP_FNM_DOTMATCH), pathname = flags & SP_FNM_PATHNAME;
  const int escape = !(flags & SP_FNM_NOESCAPE), nocase = flags & SP_FNM_CASEFOLD;
  const char *ptmp = NULL, *stmp = NULL;
  const char *p = *pcur, *s = *scur;
#define SP_FNM_UNESC(q) ((escape && *(q) == '\\') ? (q) + 1 : (q))
#define SP_FNM_END(q) (!*(q) || (pathname && *(q) == '/'))
#define SP_FNM_RET(v) do { *pcur = p; *scur = s; return (v); } while (0)
  if (period && *s == '.' && *SP_FNM_UNESC(p) != '.') SP_FNM_RET(0);
  for (;;) {
    if (*p == '*') {
      do { p++; } while (*p == '*');
      if (SP_FNM_END(SP_FNM_UNESC(p))) { p = SP_FNM_UNESC(p); SP_FNM_RET(1); }
      if (SP_FNM_END(s)) SP_FNM_RET(0);
      ptmp = p; stmp = s;
      continue;
    }
    if (*p == '?') {
      if (SP_FNM_END(s)) SP_FNM_RET(0);
      p++; s += sp_fnm_clen(s);
      continue;
    }
    if (*p == '[') {
      if (SP_FNM_END(s)) SP_FNM_RET(0);
      const char *t = sp_fnm_bracket(p + 1, s, flags);
      if (t) { p = t; s += sp_fnm_clen(s); continue; }
      goto failed;
    }
    p = SP_FNM_UNESC(p);
    if (SP_FNM_END(s)) SP_FNM_RET(SP_FNM_END(p));
    if (SP_FNM_END(p)) goto failed;
    {
      int pv = 0, pl = sp_fnm_clen_v(p, &pv), sl = sp_fnm_clen(s);
      if (pv && pl == sl && (memcmp(p, s, (size_t)pl) == 0 ||
                       (nocase && sp_fnm_code(p, 1) == sp_fnm_code(s, 1)))) {
        p += pl; s += sl;
        continue;
      }
    }
  failed:
    if (ptmp && stmp) { p = ptmp; stmp += sp_fnm_clen(stmp); s = stmp; continue; }
    SP_FNM_RET(0);
  }
#undef SP_FNM_UNESC
#undef SP_FNM_END
#undef SP_FNM_RET
}
/* CRuby's fnmatch: component by component under FNM_PATHNAME, where a run
   of "**" + "/" retries the rest of the pattern at each later directory,
   never descending into a hidden one unless FNM_DOTMATCH. */
static int sp_fnm_match(const char *p, const char *s, int flags) {
  const int period = !(flags & SP_FNM_DOTMATCH);
  const char *ptmp = NULL, *stmp = NULL;
  if (!(flags & SP_FNM_PATHNAME)) return sp_fnm_helper(&p, &s, flags);
  for (;;) {
    if (p[0] == '*' && p[1] == '*' && p[2] == '/') {
      do { p += 3; } while (p[0] == '*' && p[1] == '*' && p[2] == '/');
      ptmp = p; stmp = s;
    }
    if (sp_fnm_helper(&p, &s, flags)) {
      while (*s && *s != '/') s += sp_fnm_clen(s);
      if (*p && *s) { p++; s++; continue; }
      if (!*p && !*s) return 1;
    }
    if (ptmp && stmp && !(period && *stmp == '.')) {
      while (*stmp && *stmp != '/') stmp += sp_fnm_clen(stmp);
      if (*stmp) { p = ptmp; stmp++; s = stmp; continue; }
    }
    return 0;
  }
}
/* One pattern COMPONENT against one directory entry name, by the matcher
   File.fnmatch answers with, so a character class, an escape or a
   multibyte character means the same thing in both (#4252). No
   FNM_PATHNAME: the component holds no separator by construction. A
   leading dot is hidden unless the pattern asks for one or the glob runs
   under FNM_DOTMATCH, which is CRuby's rule. */
static int sp_glob_fold = 0;   /* the directory the walk reads does not tell letter cases apart */
static int sp_glob_comp_match(const char *comp, const char *name) {
  return sp_fnm_match(comp, name, (sp_glob_dotmatch ? SP_FNM_DOTMATCH : 0) | (sp_glob_flags & SP_FNM_NOESCAPE) |
                                  (sp_glob_fold ? SP_FNM_CASEFOLD : 0));
}

/* Whether a component is read from its directory by the matcher: one with
   a wildcard an escape does not take, as CRuby's has_magic. Any other is a
   name, its escapes removed (sp_glob_unescape): "foo\\ bar" names
   "foo bar". FNM_NOESCAPE makes a backslash a character of the name. */
static int sp_glob_has_meta(const char *comp) {
  int escape = !(sp_glob_flags & SP_FNM_NOESCAPE);
  for (const char *p = comp; *p; p++) {
    if (escape && *p == '\\') { if (!*++p) break; continue; }
    if (*p == '*' || *p == '?' || *p == '[') return 1;
  }
  return 0;
}
static void sp_glob_unescape(const char *comp, char *out, size_t cap) {
  int escape = !(sp_glob_flags & SP_FNM_NOESCAPE);
  size_t n = 0;
  for (const char *p = comp; *p && n + 1 < cap; p++) {
    if (escape && *p == '\\' && p[1]) p++;
    out[n++] = *p;
  }
  out[n] = 0;
}

/* Whether the directory's volume tells letter cases apart, which decides
   how a glob matches the names under it with a wildcard, as CRuby's glob
   asks each directory it opens (dir.c, is_case_sensitive): under a folding
   one the matcher takes FNM_CASEFOLD, which folds the ASCII letters, as
   CRuby's does. On macOS the volume says (pathconf's _PC_CASE_SENSITIVE:
   APFS and HFS+ as the system makes them fold, a volume made
   case-sensitive does not); a pathconf that fails keeps the cases.
   Elsewhere every volume keeps them: Windows folds under CRuby
   (FNM_SYSCASE), which this does not follow, untried. */
#if defined(__APPLE__) && defined(_PC_CASE_SENSITIVE)
static int sp_glob_dir_folds(const char *fsdir) { return pathconf(fsdir[0] ? fsdir : ".", _PC_CASE_SENSITIVE) == 0; }
#else
static int sp_glob_dir_folds(const char *fsdir) { (void)fsdir; return 0; }
#endif

/* The name of a path as the disk spells it, for a literal component: a
   folding volume finds "A.txt" for a.txt and "\xC3\xA9.txt" for
   "\xC3\x89.txt", by its own rule (APFS folds Unicode letters, the
   matcher the ASCII ones), and CRuby answers the name the disk holds
   (dir.c, replace_real_basename). On macOS the volume tells it
   (getattrlist, ATTR_CMN_NAME); elsewhere, and when the ask fails, the
   component is its own name. Answers 0 for the latter. */
#if defined(__APPLE__)
#include <sys/attr.h>
static int sp_glob_disk_name(const char *path, char *out, size_t cap) {
  struct attrlist al;
  struct { uint32_t len; attrreference_t ref; char name[NAME_MAX + 1]; } __attribute__((aligned(4), packed)) buf;
  memset(&al, 0, sizeof al);
  al.bitmapcount = ATTR_BIT_MAP_COUNT;
  al.commonattr = ATTR_CMN_NAME;
  if (getattrlist(path, &al, &buf, sizeof buf, FSOPT_NOFOLLOW) != 0) return 0;
  size_t n = buf.ref.attr_length;   /* the name and its NUL */
  const char *name = (const char *)&buf.ref + buf.ref.attr_dataoffset;
  if (n == 0 || n > cap || name + n > (const char *)&buf + sizeof buf) return 0;
  memcpy(out, name, n);
  out[n - 1] = 0;
  return 1;
}
#else
static int sp_glob_disk_name(const char *path, char *out, size_t cap) { (void)path; (void)out; (void)cap; return 0; }
#endif

static void sp_glob_push(sp_StrArray *a, const char *path) {
  size_t len = strlen(path);
  char *copy = sp_str_alloc(len);
  memcpy(copy, path, len + 1);
  sp_StrArray_push_e(a, sp_String_new_shared(copy));
}

static int sp_glob_is_dir(const char *path) {
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int sp_glob_exists(const char *path) {
  struct stat st;
  return lstat(path, &st) == 0;
}

/* The separator between a directory the walk is in and a name under it, and
   the root an absolute pattern's walk starts from. On Windows a root is "/"
   or a drive's "C:/", and one that already ends in a separator takes none
   (the shim reads "//tmp" as a UNC name, not as /tmp). Elsewhere they spell
   exactly what the walk always wrote. */
#if defined(_WIN32)
static const char *sp_glob_sep(const char *fsdir) {
  size_t n = strlen(fsdir);
  return (n == 0 || fsdir[n - 1] == '/') ? "" : "/";
}
#define SP_GLOB_SEP(fsdir) sp_glob_sep(fsdir)
#define SP_GLOB_ROOT root
#else
#define SP_GLOB_SEP(fsdir) fsdir[0] ? "/" : ""
#define SP_GLOB_ROOT "/"
#endif

/* The walk follows CRuby's glob_helper (dir.c). A pattern is a row of
   components, and a directory is visited once with the SET of the positions
   in that row that apply there, as a bit mask: a recursive double star at
   position i stays at i in every real subdirectory and also lets position
   i + 1 apply here (zero levels), so the ways of dividing the levels between
   stars meet in one visit and a path is answered once. A position equal to
   the count of components is the end of the pattern: the path itself is an
   answer, spelled with a separator when the pattern ended in one (then only
   a directory is). Where any position here is a wildcard or a recursive
   star the directory is read, its names sorted unless sort: false said not
   to, and every position is matched against each name in turn; the answer
   for a name comes before those beneath it, so the order is depth first, as
   CRuby's. Where every position is a literal name the directory is not read
   and the name is joined on. A component with a brace, reached other than
   by a recursive star, expands the rest of the pattern from here, and each
   alternative is walked from this directory in turn; after a recursive star
   a brace component matches a name when one of its alternatives does.
   "." is an entry only of a directory reached by literal names alone (and
   only without a recursive star here unless under FNM_DOTMATCH); ".."
   never is one. A recursive star descends only into a real directory, not
   a symlink to one, and into a hidden one only under FNM_DOTMATCH. */
typedef unsigned long long sp_glob_mask;
#define SP_GLOB_MAXCOMP 63
typedef struct {
  char *comps[SP_GLOB_MAXCOMP];
  int ncomp;
  int dir_only;                          /* the pattern ended in a separator */
  unsigned char rec[SP_GLOB_MAXCOMP];    /* the component is a recursive star */
  unsigned char brace[SP_GLOB_MAXCOMP];  /* the component holds a brace */
  sp_StrArray *a;
} sp_glob_pat;
static int sp_glob_sorted = 1;   /* sort: false turns the per-directory sort off */
typedef int (*sp_brace_fn)(const char *pattern, void *ctx);
static int sp_brace_expand(const char *pattern, int escape, sp_brace_fn each, void *ctx);

typedef struct { size_t off; unsigned char dtype; } sp_glob_ent;
static SP_TLS const char *sp_glob_sort_arena = NULL;
static int sp_glob_ent_cmp(const void *x, const void *y) {
  const char *a = sp_glob_sort_arena;
  return strcmp(a + ((const sp_glob_ent *)x)->off, a + ((const sp_glob_ent *)y)->off);
}

/* Whether a component holds a brace an escape does not take */
static int sp_glob_has_brace(const char *comp) {
  int escape = !(sp_glob_flags & SP_FNM_NOESCAPE);
  for (const char *p = comp; *p; p++) {
    if (escape && *p == '\\' && p[1]) { p++; continue; }
    if (*p == '{') return 1;
  }
  return 0;
}

/* Split `buf` (no root, written over) into `g`'s components at each
   separator outside a [...] or {...}, as CRuby's find_dirsep does. A
   trailing separator makes the pattern name directories; a double star a
   separator follows is recursive, and recursive stars in a row are one.
   Answers 0 when the pattern has more components than the walk holds. */
static int sp_glob_parse(char *buf, sp_glob_pat *g) {
  int escape = !(sp_glob_flags & SP_FNM_NOESCAPE);
  g->ncomp = 0;
  g->dir_only = 0;
  char *p = buf;
  while (*p) {
    char *q = p;
    int bnest = 0, in_br = 0;
    for (; *q; q++) {
      if (escape && *q == '\\' && q[1]) { q++; continue; }
      if (*q == '{') bnest++;
      else if (*q == '}' && bnest > 0) bnest--;
      else if (*q == '[') in_br = 1;
      else if (*q == ']') in_br = 0;
      else if (*q == '/' && !bnest && !in_br) break;
    }
    int sep = *q == '/';
    *q = 0;
    if (*p) {                            /* a doubled separator contributes nothing */
      int rec = sep && strcmp(p, "**") == 0;
      if (!(rec && g->ncomp > 0 && g->rec[g->ncomp - 1])) {
        if (g->ncomp == SP_GLOB_MAXCOMP) return 0;
        g->comps[g->ncomp] = p;
        g->rec[g->ncomp] = (unsigned char)rec;
        g->brace[g->ncomp] = (unsigned char)(!rec && sp_glob_has_brace(p));
        g->ncomp++;
      }
      g->dir_only = sep;
    }
    if (!sep) break;
    p = q + 1;
  }
  return 1;
}

static void sp_glob_helper(const sp_glob_pat *g, const char *fsdir, const char *outpath,
                           sp_glob_mask set, int skipdot, int known);

/* A brace component reached here: each alternative of the rest of the
   pattern, walked from this directory */
typedef struct { const sp_glob_pat *g; const char *fsdir, *outpath; int skipdot, known; } sp_glob_brace_ctx;
static int sp_glob_brace_each(const char *pattern, void *ctx) {
  sp_glob_brace_ctx *b = (sp_glob_brace_ctx *)ctx;
  size_t n = strlen(pattern);
  char *buf = (char *)malloc(n + 1);
  if (!buf) sp_oom_die();
  memcpy(buf, pattern, n + 1);
  sp_glob_pat *sub = (sp_glob_pat *)malloc(sizeof(sp_glob_pat));
  if (!sub) sp_oom_die();
  sub->a = b->g->a;
  if (sp_glob_parse(buf, sub)) sp_glob_helper(sub, b->fsdir, b->outpath, 1, b->skipdot, b->known);
  free(sub);
  free(buf);
  return sp_glob_bad;
}
/* A brace component after a recursive star: one name against each
   alternative */
typedef struct { const char *name; } sp_glob_brace_name;
static int sp_glob_brace_match(const char *pattern, void *ctx) {
  return sp_glob_comp_match(pattern, ((sp_glob_brace_name *)ctx)->name) || sp_glob_bad;
}

static inline char *sp_glob_join_fspath(char *stack_buf, size_t stack_cap,
                                        const char *dir, size_t dir_len,
                                        const char *sep, size_t sep_len,
                                        const char *name, size_t name_len) {
  if (dir_len > SIZE_MAX - sep_len - 1 || name_len > SIZE_MAX - dir_len - sep_len - 1)
    sp_oom_die();
  size_t need = dir_len + sep_len + name_len + 1;
  char *dst = need <= stack_cap ? stack_buf : (char *)malloc(need);
  if (!dst) sp_oom_die();
  memcpy(dst, dir, dir_len);
  memcpy(dst + dir_len, sep, sep_len);
  memcpy(dst + dir_len + sep_len, name, name_len + 1);
  return dst;
}

/* `fsdir` is the path the visit is at ("" is the process's own directory),
   `outpath` how an answer there is spelled; `known`: 1 when the readdir
   that named the path saw it exist */
static void sp_glob_helper(const sp_glob_pat *g, const char *fsdir, const char *outpath,
                           sp_glob_mask set, int skipdot, int known) {
  int plain = 0, magical = 0, recursive = 0, brace = 0, match_all = 0, match_dir = 0, first = -1;
  for (int i = 0; i <= g->ncomp; i++) {
    if (!(set & (1ULL << i))) continue;
    if (first < 0) first = i;
    int q = i, after_rec = 0;
    if (i < g->ncomp && g->rec[i]) { recursive = 1; q = i + 1; after_rec = 1; }
    if (q == g->ncomp) { if (g->dir_only) match_dir = 1; else match_all = 1; }
    else if (g->brace[q]) { if (!after_rec || strchr(g->comps[q], '/')) brace = 1; }
    else if (sp_glob_has_meta(g->comps[q])) magical = 1;
    else plain = 1;
  }
  size_t olen = strlen(outpath);
  if (brace) {
    /* the rest of the pattern from the first position here, spelled again */
    size_t n = 2;
    for (int i = first; i < g->ncomp; i++) n += strlen(g->comps[i]) + 1;
    char *rest = (char *)malloc(n);
    if (!rest) sp_oom_die();
    size_t pos = 0;
    for (int i = first; i < g->ncomp; i++) {
      if (i > first) rest[pos++] = '/';
      size_t clen = strlen(g->comps[i]);
      memcpy(rest + pos, g->comps[i], clen);
      pos += clen;
    }
    if (g->dir_only) rest[pos++] = '/';
    rest[pos] = '\0';
    sp_glob_brace_ctx b = { g, fsdir, outpath, skipdot, known };
    (void)sp_brace_expand(rest, !(sp_glob_flags & SP_FNM_NOESCAPE), sp_glob_brace_each, &b);
    free(rest);
    return;
  }
  if (fsdir[0]) {
    struct stat st;
    if (match_all && (known || lstat(fsdir, &st) == 0)) sp_glob_push(g->a, outpath);
    if (match_dir && stat(fsdir, &st) == 0 && S_ISDIR(st.st_mode)) {
      char withslash[2048];
      snprintf(withslash, sizeof withslash, "%s%s", outpath, olen && outpath[olen - 1] == '/' ? "" : "/");
      sp_glob_push(g->a, withslash);
    }
  }
  /* what a name under this directory is spelled after */
  char prefix[2048];
  snprintf(prefix, sizeof prefix, "%s%s", outpath, olen && outpath[olen - 1] != '/' ? "/" : "");
  char fspath[2048], outp[2048];
  if (magical || recursive) {
    DIR *d = opendir(fsdir[0] ? fsdir : ".");
    if (!d) return;
    int fold = sp_glob_dir_folds(fsdir);
    sp_glob_ent *ents = NULL;
    size_t n = 0, cap = 0;
    char *arena = NULL;
    size_t alen = 0, acap = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
      const char *name = e->d_name;
      if (name[0] == '.' && name[1] == '.' && name[2] == 0) continue;
      size_t nlen = strlen(name) + 1;
      if (n == cap) {
        size_t ncap = cap ? cap * 2 : 16;
        sp_glob_ent *grown = (sp_glob_ent *)realloc(ents, ncap * sizeof(sp_glob_ent));
        if (!grown) { closedir(d); free(ents); free(arena); sp_oom_die(); }
        ents = grown;
        cap = ncap;
      }
      if (alen + nlen > acap) {
        size_t nacap = acap ? acap * 2 : 256;
        while (nacap < alen + nlen) nacap *= 2;
        char *agrown = (char *)realloc(arena, nacap);
        if (!agrown) { closedir(d); free(ents); free(arena); sp_oom_die(); }
        arena = agrown;
        acap = nacap;
      }
      memcpy(arena + alen, name, nlen);
      ents[n].off = alen;
#if defined(DT_DIR) && defined(DT_UNKNOWN)
      ents[n].dtype = (unsigned char)e->d_type;
#else
      ents[n].dtype = 0;
#endif
      alen += nlen;
      n++;
    }
    closedir(d);
    if (sp_glob_sorted && n > 1) {
      sp_glob_sort_arena = arena;
      qsort(ents, n, sizeof(sp_glob_ent), sp_glob_ent_cmp);
    }
    int lim = sp_glob_dotmatch ? 2 : 1;
    size_t prefix_len = strlen(prefix);
    size_t fsdir_len = strlen(fsdir);
    const char *fssep = SP_GLOB_SEP(fsdir);
    size_t fssep_len = strlen(fssep);
    for (size_t k = 0; k < n && !sp_glob_bad; k++) {
      const char *name = arena + ents[k].off;
      int dotfile = 0;
      if (name[0] == '.') {
        dotfile = 1;
        if (name[1] == 0) {
          if (recursive && !sp_glob_dotmatch) continue;
          if (skipdot) continue;
          dotfile = 2;
        }
      }
      /* a path longer than the walk spells is no answer, not a truncated one */
      size_t name_len = strlen(name);
      if (prefix_len + name_len >= sizeof outp) continue;
      char *fsp = NULL;
      int realdir = 0;
      if (recursive && dotfile < lim) {
#if defined(DT_DIR) && defined(DT_UNKNOWN)
        unsigned char dt = ents[k].dtype;
        if (dt == DT_DIR) realdir = 1;
        else if (dt != DT_UNKNOWN) realdir = 0;
        else {
          fsp = sp_glob_join_fspath(fspath, sizeof fspath, fsdir, fsdir_len, fssep, fssep_len, name, name_len);
          struct stat lst;
          realdir = lstat(fsp, &lst) == 0 && S_ISDIR(lst.st_mode);
        }
#else
        fsp = sp_glob_join_fspath(fspath, sizeof fspath, fsdir, fsdir_len, fssep, fssep_len, name, name_len);
        struct stat lst;
        realdir = lstat(fsp, &lst) == 0 && S_ISDIR(lst.st_mode);
#endif
      }
      sp_glob_mask next = 0;
      for (int i = 0; i < g->ncomp && !sp_glob_bad; i++) {
        if (!(set & (1ULL << i))) continue;
        int q = i;
        if (g->rec[i]) {
          if (realdir) next |= 1ULL << i;
          q = i + 1;
        }
        if (q >= g->ncomp) continue;
        /* the walk below sets the fold of its own directory */
        sp_glob_fold = fold;
        if (g->brace[q]) {
          sp_glob_brace_name bn = { name };
          if (sp_brace_expand(g->comps[q], !(sp_glob_flags & SP_FNM_NOESCAPE), sp_glob_brace_match, &bn) && !sp_glob_bad) next |= 1ULL << (q + 1);
        }
        else if (sp_glob_comp_match(g->comps[q], name)) next |= 1ULL << (q + 1);
      }
      if (!sp_glob_bad && next) {
        if (!fsp) fsp = sp_glob_join_fspath(fspath, sizeof fspath, fsdir, fsdir_len, fssep, fssep_len, name, name_len);
        memcpy(outp, prefix, prefix_len);
        memcpy(outp + prefix_len, name, name_len + 1);
        sp_glob_helper(g, fsp, outp, next, 1, 1);
      }
      if (fsp && fsp != fspath) free(fsp);
      if (sp_glob_bad) break;
    }
    free(ents);
    free(arena);
  }
  else if (plain) {
    sp_glob_mask left = set;
    for (int i = 0; i < g->ncomp && !sp_glob_bad; i++) {
      if (!(left & (1ULL << i))) continue;
      /* the name, its escapes removed; an escaped separator leaves one in
         it ("a\\/x" names "a/x"), so it can be more than one level */
      char comp[2048];
      sp_glob_unescape(g->comps[i], comp, sizeof comp);
      sp_glob_mask next = 1ULL << (i + 1);
      for (int j = i + 1; j < g->ncomp; j++)
        if ((left & (1ULL << j)) && strcmp(g->comps[j], g->comps[i]) == 0) { next |= 1ULL << (j + 1); left &= ~(1ULL << j); }
      /* a literal name needs no readdir: join it, its last level spelled as
         the disk does (a folding volume finds the name in another case), as
         CRuby's replace_real_basename spells only the basename */
      if ((size_t)snprintf(fspath, sizeof fspath, "%s%s%s", fsdir, SP_GLOB_SEP(fsdir), comp) >= sizeof fspath) continue;
      char name[2048], disk[NAME_MAX + 1];
      const char *slash = strrchr(comp, '/');
      const char *last = slash ? slash + 1 : comp;
      size_t dirlen = (size_t)(last - comp);
      snprintf(name, sizeof name, "%s", comp);
      /* ("." and ".." name a directory by another path: the disk's name for
         them is that directory's own, which is no name under this one) */
      int dots = last[0] == '.' && (last[1] == 0 || (last[1] == '.' && last[2] == 0));
      if (!dots && last[0] && sp_glob_exists(fspath) && sp_glob_disk_name(fspath, disk, sizeof disk) && strcmp(disk, last)) {
        snprintf(name + dirlen, sizeof name - dirlen, "%s", disk);
        if ((size_t)snprintf(fspath, sizeof fspath, "%s%s%s", fsdir, SP_GLOB_SEP(fsdir), name) >= sizeof fspath) continue;
      }
      if ((size_t)snprintf(outp, sizeof outp, "%s%s", prefix, name) >= sizeof outp) continue;
      sp_glob_helper(g, fspath, outp, next, skipdot, 0);
    }
  }
}

static void sp_glob_start(void) { sp_glob_defer = 1; sp_glob_bad = 0; }
/* The walk is over and has closed what it opened: raise the matcher's
   deferred error, with FNM_DOTMATCH off again as a finished glob leaves it */
static void sp_glob_finish(void) {
  sp_glob_defer = 0;
  if (!sp_glob_bad) return;
  sp_glob_bad = 0;
  sp_glob_dotmatch = 0;
  sp_glob_flags = 0;
  sp_glob_sorted = 1;
  sp_raise_cls("ArgumentError", (&("\xff" "invalid byte sequence in UTF-8")[1]));
}

/* The old entry point, kept for its callers: everything under `fsdir` whose
   basename matches `tail`. */
void sp_dir_glob_rec(const char *fsdir, const char *outprefix,
                     const char *tail, sp_StrArray *a) {
  char tbuf[1024];
  snprintf(tbuf, sizeof tbuf, "**/%s", tail && tail[0] ? tail : "*");
  sp_glob_pat g;
  g.a = a;
  if (!sp_glob_parse(tbuf, &g)) return;
  sp_glob_start();
  sp_glob_helper(&g, fsdir && fsdir[0] && strcmp(fsdir, ".") ? fsdir : "", outprefix ? outprefix : "", 1, 0, 0);
  sp_glob_finish();
}

sp_StrArray *sp_dir_glob(const char *pattern);
/* Dir.glob(pat, File::FNM_DOTMATCH) (#2828) */
sp_StrArray *sp_dir_glob_dot(const char *pattern) {SP_GC_ROOT_STR(pattern);
  sp_glob_dotmatch = 1;
  sp_StrArray *a = sp_dir_glob(pattern);
  sp_glob_dotmatch = 0;
  return a;
}

/* One pattern into `a`. A relative pattern is walked from `base` (NULL or
   "" is the current directory), and its answers are spelled relative to
   it, as Dir.glob(pattern, base:) answers. */
static void sp_dir_glob_one(const char *pattern, const char *base, sp_StrArray *a) {
  char buf[2048];
  /* a pattern that does not fit in buf matches nothing; snprintf would
     truncate it */
  if (strlen(pattern) >= sizeof buf) return;
  snprintf(buf, sizeof buf, "%s", pattern);
#if defined(_WIN32)
  size_t rootn = sp_file_path_root_len(buf);
  int absolute = rootn > 0;
  /* the root a walk starts from: "/", a drive's "C:/", or a share's
     "//server/share/", with slashes */
  char root[sizeof buf + 1] = "/";
  if (rootn > 1) {
    size_t k = rootn;
    memcpy(root, buf, k);
    if (!SP_FILE_PATH_SEP(root[k - 1])) root[k++] = '/';
    root[k] = 0;
    for (char *c = root; *c; c++) if (*c == '\\') *c = '/';
  }
  char *p = buf + rootn;
#else
  int absolute = (buf[0] == '/');
  char *p = buf + (absolute ? 1 : 0);
#endif
  sp_glob_pat g;
  g.a = a;
  if (!sp_glob_parse(p, &g)) return;
  /* a pattern of only separators names the root, spelled as given */
  if (g.ncomp == 0) { if (absolute && sp_glob_exists(SP_GLOB_ROOT)) sp_glob_push(a, pattern); return; }
  const char *start = absolute ? SP_GLOB_ROOT : (base ? base : "");
  sp_glob_helper(&g, start, absolute ? SP_GLOB_ROOT : "", 1, 0, 0);
}

/* CRuby expands `{a,b}` before matching, and the system matcher does not do it
   at all, so it is expanded here: one alternative at a time, recursively, so
   nested and multiple braces both work, to any depth. `each` takes every brace-free pattern
   in turn; a nonzero answer from it stops the expansion and is the answer.
   Dir.glob collects from every alternative, File.fnmatch with FNM_EXTGLOB
   stops at the first that matches. */
/* `escape` is whether a backslash escapes (FNM_NOESCAPE turns it off).
   An unclosed "{" returns 0 so Dir.glob and File.fnmatch return no match,
   matching CRuby's brace expansion. */
static int sp_brace_expand(const char *pattern, int escape, sp_brace_fn each, void *ctx) {
  const char *open = NULL;
  int nest = 0;
  for (const char *q = pattern; *q; q++) {
    if (escape && *q == '\\' && q[1]) { q++; continue; }
    if (*q == '{') { open = q; break; }
  }
  if (!open) return each(pattern, ctx);
  const char *close = NULL;
  for (const char *q = open; *q; q++) {
    if (escape && *q == '\\' && q[1]) { q++; continue; }
    if (*q == '{') nest++;
    else if (*q == '}') { nest--; if (nest == 0) { close = q; break; } }
  }
  if (!close) return 0;
  size_t prelen = (size_t)(open - pattern), postlen = strlen(close + 1);
  const char *alt = open + 1;
  nest = 0;
  for (const char *q = open + 1; q <= close; q++) {
    if (escape && *q == '\\' && q[1]) { q++; continue; }
    if (*q == '{') nest++;
    else if (*q == '}' && nest > 0) nest--;
    if ((*q == ',' && nest == 0) || q == close) {
      size_t altlen = (size_t)(q - alt);
      char *expanded = (char *)malloc(prelen + altlen + postlen + 1);
      if (!expanded) sp_oom_die();
      memcpy(expanded, pattern, prelen);
      memcpy(expanded + prelen, alt, altlen);
      memcpy(expanded + prelen + altlen, close + 1, postlen + 1);
      int r = sp_brace_expand(expanded, escape, each, ctx);
      free(expanded);
      if (r) return r;
      alt = q + 1;
    }
  }
  return 0;
}

typedef struct { const char *base; sp_StrArray *a; } sp_glob_ctx;
static int sp_dir_glob_each(const char *pattern, void *ctx) {
  sp_glob_ctx *g = (sp_glob_ctx *)ctx;
  sp_dir_glob_one(pattern, g->base, g->a);
  return sp_glob_bad;
}
/* A pattern that starts with a brace is expanded whole first, each
   alternative globbed in turn, as CRuby's ruby_glob0 does; a brace later in
   a pattern is the walk's (sp_glob_helper). */
static void sp_dir_glob_braces(const char *pattern, const char *base, sp_StrArray *a) {
  if (pattern[0] != '{') { sp_dir_glob_one(pattern, base, a); return; }
  sp_glob_ctx g = { base, a };
  (void)sp_brace_expand(pattern, !(sp_glob_flags & SP_FNM_NOESCAPE), sp_dir_glob_each, &g);
}

/* Dir.glob(pattern, base: dir) */
sp_StrArray *sp_dir_glob_base(const char *pattern, const char *base) {
  /* the pattern is often a fresh interpolation temp, unrooted at the call
     site; the per-match sp_str_allocs below can collect it mid-walk */
  SP_GC_ROOT_STR(pattern);
  SP_GC_ROOT_STR(base);
  sp_StrArray *a = sp_StrArray_new();
  /* every matched entry sp_str_allocs inside the walk below, and enough of
     them trigger a collection mid-build -- root the result like
     sp_dir_entries_impl or it (and its pushed names) get swept under us */
  SP_GC_ROOT(a);
  if (!pattern) return a;
  sp_glob_start();
  sp_dir_glob_braces(pattern, base, a);
  sp_glob_finish();
  return a;
}

const char *sp_poly_inspect(sp_RbVal v);   /* lib/sp_poly_cold.c */
/* Dir.glob's flags and keyword options reuse the walk: FNM_DOTMATCH and
   FNM_NOESCAPE reach the matcher of each component; FNM_CASEFOLD and the
   others change nothing in a glob, as CRuby ignores them there (the case
   rule is the directory's volume's, sp_glob_dir_folds); sort: false leaves
   each directory's names in the order the filesystem gives. */
sp_StrArray *sp_dir_glob_flags(const char *pattern, const char *base, sp_int flags, sp_RbVal sort) {
  SP_GC_ROOT_STR(pattern); SP_GC_ROOT_STR(base); SP_GC_ROOT_RBVAL(sort);
  if (sort.tag != SP_TAG_BOOL)
    sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as sort: %s", sp_poly_inspect(sort)));
  int old_dotmatch = sp_glob_dotmatch, old_flags = sp_glob_flags;
  sp_glob_dotmatch = (flags & SP_FNM_DOTMATCH) != 0;
  sp_glob_flags = (int)flags;
  sp_glob_sorted = sort.v.i != 0;
  sp_StrArray *a = sp_dir_glob_base(pattern, base);
  sp_glob_sorted = 1;
  sp_glob_dotmatch = old_dotmatch;
  sp_glob_flags = old_flags;
  return a;
}

sp_StrArray *sp_dir_glob_options(const char *pattern, const char *base, sp_bool dotmatch, sp_RbVal sort) {
  return sp_dir_glob_flags(pattern, base, dotmatch ? SP_FNM_DOTMATCH : 0, sort);
}

sp_StrArray *sp_dir_glob(const char *pattern) { return sp_dir_glob_base(pattern, NULL); }

/* ---- File.read/size/mtime/join/readlines + Math.lgamma (cold) ---- */

const char *sp_file_join(const char **parts, int n) {
  int bytes = 0;
  for (int i = 0; i < n; i++) bytes |= sp_path_is_bytes(parts[i]);
  /* CRuby boundary rule (#2785): exactly one separator joins adjacent
     components -- when the accumulated path already ends with '/', the next
     component's leading '/'s are dropped; otherwise one is inserted. */
  /* The parts are read in full before the result is allocated: a part may
     be a String nothing else holds -- a #to_path's fresh answer -- and the
     allocation can collect it. */
  size_t total = 0;
  for (int i = 0; i < n; i++) {
    sp_file_path_nil(parts[i]);
    size_t pl = strlen(parts[i]);
    if (pl >= SIZE_MAX - total) sp_oom_die();
    total += pl + 1;
  }
  if (total == SIZE_MAX) sp_oom_die();
  char sb[512];
  char *tmp = total < sizeof(sb) ? sb : (char *)malloc(total + 1);
  if (!tmp) sp_oom_die();
  size_t off = 0;
  for (int i = 0; i < n; i++) {
    const char *p = parts[i] ? parts[i] : "";
    if (i > 0) {
      if (off > 0 && tmp[off - 1] == '/') { while (*p == '/') p++; }
      else if (*p != '/') tmp[off++] = '/';
    }
    size_t l = strlen(p);
    memcpy(tmp + off, p, l); off += l;
  }
  char *r = sp_str_alloc(off);
  memcpy(r, tmp, off);
  if (tmp != sb) free(tmp);
  r[off] = 0;
  return sp_path_label(r, bytes);
}

sp_StrArray *sp_file_readlines_sep(const char *path, const char *sep, sp_bool chomp);
extern const char *sp_errno_class_name(int e);   /* lib/sp_exc.c: the Errno:: class for a C errno */
/* The end of a getline walk: buf and fp go, and a read that failed (the path
   is a directory) raises, as CRuby's fill of the buffer does. */
static void sp_file_lines_done(FILE *fp, char *buf, const char *path) {
  int e = ferror(fp) ? errno : 0, fd = fileno(fp);
  free(buf);
  fclose(fp);
  if (e) sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s @ io_fillbuf - fd:%d %s", strerror(e), fd, path ? path : ""));
}
FILE *sp_fopen_waits(const char *path, const char *mode);   /* (below, beside File.open) */
sp_StrArray *sp_file_readlines(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  if (sp_rs_set) return sp_file_readlines_sep(path, sp_rs, 0);   /* an assigned `$/` */
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  FILE *_fp = sp_fopen_waits(path ? path : "", "r");
  /* a file that can't be opened raises, as CRuby's (Errno::ENOENT, ...) */
  if (!_fp) sp_file_raise_errno("rb_sysopen", path);
  /* getline answers each line whole, however long, as ARGF's gets reads it */
  char *_buf = NULL;
  size_t _cap = 0;
  ssize_t _n;
  while ((_n = SP_SIG_BLOCKING(getline(&_buf, &_cap, _fp))) >= 0) {
    size_t _l = (size_t)_n;
    char *_r = sp_str_alloc_raw(_l + 1);
    memcpy(_r, _buf, _l); _r[_l] = '\0';
    sp_str_set_len(_r, _l);
    if (sp_enc_default_ext_bin) sp_str_mark_binary(_r);
    sp_StrArray_push_e(a, sp_String_new_shared(_r));
  }
  sp_file_lines_done(_fp, _buf, path);
  return a;
}

sp_StrArray *sp_file_readlines_chomp(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  if (sp_rs_set) return sp_file_readlines_sep(path, sp_rs, 1);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  FILE *_fp = sp_fopen_waits(path ? path : "", "r");
  /* a file that can't be opened raises, as CRuby's (Errno::ENOENT, ...) */
  if (!_fp) sp_file_raise_errno("rb_sysopen", path);
  char *_buf = NULL;
  size_t _cap = 0;
  ssize_t _n;
  while ((_n = SP_SIG_BLOCKING(getline(&_buf, &_cap, _fp))) >= 0) {
    size_t _l = (size_t)_n;
    if (_l > 0 && _buf[_l-1] == '\n') { _buf[--_l] = '\0'; }
    if (_l > 0 && _buf[_l-1] == '\r') { _buf[--_l] = '\0'; }
    char *_r = sp_str_alloc_raw(_l + 1);
    memcpy(_r, _buf, _l); _r[_l] = '\0';
    sp_str_set_len(_r, _l);
    if (sp_enc_default_ext_bin) sp_str_mark_binary(_r);
    sp_StrArray_push_e(a, sp_String_new_shared(_r));
  }
  sp_file_lines_done(_fp, _buf, path);
  return a;
}

double sp_lgamma_pos(double x) {  /* x > 0 */
  if (x == 1.0 || x == 2.0) return 0.0;
  double corr = 0.0;
  while (x < 12.0) { corr -= log(x); x += 1.0; }
  double inv = 1.0 / x, inv2 = inv * inv;
  /* sum_{k>=1} B_2k / (2k(2k-1) x^(2k-1)) up to the 1/x^11 term */
  double series = (1.0/12.0) + (inv2 * (-(1.0/360.0) + (inv2 * ((1.0/1260.0)
                  + (inv2 * (-(1.0/1680.0) + (inv2 * (1.0/1188.0))))))));
  return corr + ((x - 0.5) * log(x)) - x + (0.5 * log(2.0 * M_PI)) + (series * inv);
}

#if !defined(_WIN32)
double lgamma_r(double, int *);   /* (macOS declares it only under _REENTRANT) */
#endif
sp_PolyArray *sp_math_lgamma(double x) {
  int sign = 1; double v;
  /* -Infinity is outside lgamma's domain and raises, as CRuby's does for it
     and for no other argument; the message names the function unquoted, like
     the other Math.* ones. +Infinity is the limit gamma grows to: the series
     below would compute inf - inf there and answer NaN. */
  if (x == -INFINITY)
    sp_raise_cls("Math::DomainError", "Numerical argument is out of domain - lgamma");
#if !defined(_WIN32)
  /* the C library's, CRuby's own: exact to the last digit, where the series
     below drifts in the last two or three */
  if (!(x <= 0.0 && x == floor(x))) {
    v = isinf(x) ? INFINITY : lgamma_r(x, &sign);
    if (isinf(x)) sign = 1;
  }
  else
#endif
  if (x > 0.0) {
    v = isinf(x) ? INFINITY : sp_lgamma_pos(x);
  }
  else if (x == floor(x)) {
    /* pole at every non-positive integer -- detect it directly, since
       sin(M_PI * x) is not exactly 0 there in floating point (#3016).
       gamma approaches -inf from the -0 side, so -0.0 alone reports sign
       -1 (CRuby/C99 lgamma_r) (#3116). The sign at a pole is unspecified
       by C99, so CRuby's answer follows its libm: glibc says -1 at every
       negative integer and macOS says 1. Spinel answers what Ruby's own
       documentation lists (lgamma(-1.0) # => [Infinity, -1], and -2.0,
       -3.0, -4.0 alike), which is the glibc answer the CI runners give;
       Ruby decides +-0.0 itself, so only +0.0 keeps 1. ruby/spec leaves the
       sign at -1 unchecked. */
    v = INFINITY;
    sign = (x == 0.0 && !signbit(x)) ? 1 : -1;
  }
  else {
    double s = sin(M_PI * x);
    if (s < 0.0) sign = -1;
    v = log(M_PI / fabs(s)) - sp_lgamma_pos(1.0 - x);
  }
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  sp_PolyArray_push(r, sp_box_float(v));
  sp_PolyArray_push(r, sp_box_int(sign));
  return r;
}

/* Read from the stream's current position to EOF.
   The seek size is a HINT, never the length: /proc and /sys entries, FIFOs and
   character devices all report 0 and still yield bytes, and an ordinary file
   can grow between the size query and the read. Sizing the buffer from it and
   stopping there answered "" for the whole of /proc -- silently, since a short
   read is indistinguishable from an empty file (#3411). The hint only picks
   the initial capacity, so the common case is still one allocation and one
   fread. A failed read stops there and leaves its errno in *err (0 when the
   stream reached EOF), so the caller raises it under its own name. */
#define SP_COLD_STR_MAX_LEN ((size_t)SP_STR_SIZE_MASK - sizeof(sp_str_hdr) - 2)

static const char *sp_slurp_from(FILE *fp, sp_File *held, int *err);
const char *sp_slurp_stream_err(FILE *fp, int *err) { return sp_slurp_from(fp, NULL, err); }
/* The same for a handle, under a use of it (sp_io_enter). stale 1 clears the
   flags an earlier read or write left on the stream first. */
const char *sp_slurp_file_err(sp_File *f, int stale, int *err) {SP_GC_ROOT(f);
  FILE *fp = sp_io_enter(f);
  if (stale) sp_io_clear_stale(fp);
  const char *r = sp_slurp_from(fp, f, err);
  sp_io_leave(f);
  return r;
}
/* held: the handle whose use a raise from here drops */
static const char *sp_slurp_from(FILE *fp, sp_File *held, int *err) {
  if (err) *err = 0;
  if (!fp) return &("\xff" "")[1];
  /* One fstat covers both EISDIR (directory: ext4 seek end is near LONG_MAX)
     and the size hint for regular files without 4 lseeks. */
  struct stat st;
  int have_st = (fstat(fileno(fp), &st) == 0);
  if (have_st && S_ISDIR(st.st_mode)) {
    if (err) *err = EISDIR;
    return &("\xff" "")[1];
  }
  char *buf = NULL;
  SP_GC_ROOT_STR(buf);
  size_t len = 0, cap = 0;
  if (have_st && S_ISREG(st.st_mode)) {
    off_t pos = ftello(fp);
    if (pos >= 0 && st.st_size > pos) {
      uint64_t rem = (uint64_t)(st.st_size - pos);
      if (rem < SP_COLD_STR_MAX_LEN) {
        size_t want = (size_t)rem + 1;
        buf = sp_str_alloc(want);
        size_t got = SP_SIG_BLOCKING(fread(buf, 1, want, fp));
        if (got < want) {
          int ferr = ferror(fp);
          if (ferr && err) { int e = errno; if (e) { *err = e; return &("\xff" "")[1]; } }
          if (got == 0) return sp_str_alloc(0);
          if (got < want / 2) {
            char *r = sp_str_alloc(got);
            memcpy(r, buf, got);
            return r;
          }
          buf[got] = 0;
          sp_str_set_len(buf, got);
          return buf;
        }
        len = got;
        cap = want;
      }
    }
  }
  if (!buf) {
    char sb[4096];
    size_t got = SP_SIG_BLOCKING(fread(sb, 1, sizeof(sb), fp));
    if (got < sizeof(sb)) {
      int ferr = ferror(fp);
      if (ferr && err) { int e = errno; if (e) { *err = e; return &("\xff" "")[1]; } }
      char *r = sp_str_alloc(got);
      if (got) memcpy(r, sb, got);
      return r;
    }
    cap = 8192;
    buf = sp_str_alloc(cap);
    memcpy(buf, sb, got);
    len = got;
  }
  for (;;) {
    if (len == cap) {
      if (cap >= SP_COLD_STR_MAX_LEN) {
        if (err) *err = ENOMEM;
        if (held) sp_io_leave(held);
        sp_raise_cls("NoMemoryError", "failed to allocate memory");
      }
      size_t ncap = cap <= SP_COLD_STR_MAX_LEN / 2 ? cap * 2 : SP_COLD_STR_MAX_LEN;
      char *nb = sp_str_alloc(ncap);
      memcpy(nb, buf, len);
      buf = nb;
      cap = ncap;
    }
    size_t want_more = cap - len;
    size_t got = SP_SIG_BLOCKING(fread(buf + len, 1, want_more, fp));
    len += got;
    if (got < want_more) {
      if (err && ferror(fp)) *err = errno;
      if (got == 0 || feof(fp) || ferror(fp)) break;
    }
  }
  if (err && *err) return &("\xff" "")[1];
  if (len < cap / 2) {
    char *r = sp_str_alloc(len);
    if (len) memcpy(r, buf, len);
    return r;
  }
  buf[len] = 0;
  sp_str_set_len(buf, len);
  return buf;
}
const char *sp_slurp_stream(FILE *fp) { return sp_slurp_stream_err(fp, NULL); }

/* IO#read with no count on a handle whose read can BLOCK -- a pipe, a socket,
   a tty. sp_slurp_stream asks fread for a whole buffer at a time, and fread
   does not come back until it has that many bytes or EOF: on a pipe that is a
   sit in the kernel between the writer's chunks, holding the OS worker, so a
   green thread slurping a pipe another green thread is still writing to never
   finished on SPINEL_WORKERS=1 -- the writer had nowhere to run.

   Park, then take exactly what arrived. The park frees the worker; the fgetc
   after it triggers the read(2) that fills stdio's buffer; and draining
   exactly what stdio then holds cannot block. Round again. (#4307) */
const char *sp_slurp_stream_parked(sp_File *f) {SP_GC_ROOT(f);
  if (!f || !f->fp) return &("\xff" "")[1];
  if (f->own_buf) {
    char sb[4096];
    char *gbuf = NULL;
    SP_GC_ROOT_STR(gbuf);
    char *buf = sb;
    size_t cap = sizeof(sb), len = 0;
    for (;;) {
      size_t avail = sp_io_pending(f);
      if (avail == 0) {
        if (!sp_io_rbuf_fill(f)) break;
        avail = sp_io_pending(f);
        if (avail == 0) continue;
      }
      if (avail > cap - len) {
        if (avail > SP_COLD_STR_MAX_LEN - len) sp_raise_cls("NoMemoryError", "failed to allocate memory");
        size_t need = len + avail;
        size_t nc = cap <= SP_COLD_STR_MAX_LEN / 2 ? cap * 2 : SP_COLD_STR_MAX_LEN;
        while (nc < need) nc = nc <= SP_COLD_STR_MAX_LEN / 2 ? nc * 2 : SP_COLD_STR_MAX_LEN;
        char *nb = sp_str_alloc(nc);
        if (len) memcpy(nb, buf, len);
        gbuf = nb;
        buf = nb;
        cap = nc;
      }
      size_t got = sp_io_rbuf_take(f, buf + len, cap - len);
      len += got;
    }
    if (buf == gbuf && len >= cap / 2) {
      gbuf[len] = 0;
      sp_str_set_len(gbuf, len);
      return gbuf;
    }
    char *r = sp_str_alloc(len);
    if (len) memcpy(r, buf, len);
    return r;
  }
  size_t cap = 8192, len = 0;
  /* the collector's memory, not malloc's: a park below can raise (a close,
     IO#timeout, a reset on a socket), or a Thread#raise or #kill can land
     in it, and neither comes back to free the buffer */
  char *buf = sp_str_alloc(cap);
  SP_GC_ROOT_STR(buf);
  for (;;) {
    if (!sp_io_wait_readable(f)) break;
    /* fgetc directly so a read error raises with io_fread's message; sp_io_getc would use io_fillbuf's */
    FILE *fp = sp_io_enter(f);
    sp_io_clear_stale(fp);
    int ch = SP_SIG_BLOCKING(fgetc(fp));
    int e = ch == EOF ? sp_io_read_errno(f) : 0;
    sp_io_leave(f);
    if (e) sp_io_raise_read_error(f, e, 0);
    if (ch == EOF) break;
    if (len + 2 >= cap) {
      if (cap >= SP_COLD_STR_MAX_LEN) sp_raise_cls("NoMemoryError", "failed to allocate memory");
      size_t nc = cap <= SP_COLD_STR_MAX_LEN / 2 ? cap * 2 : SP_COLD_STR_MAX_LEN;
      char *nb = sp_str_alloc(nc);
      memcpy(nb, buf, len);
      buf = nb; cap = nc;
    }
    buf[len++] = (char)ch;
    /* whatever the same read(2) already delivered: no kernel wait for these */
    for (;;) {
      (void)sp_io_enter(f);
      size_t avail = sp_io_pending(f);
      sp_io_leave(f);
      if (avail == 0) break;
      if (avail + 1 >= cap - len) {
        if (avail > SP_COLD_STR_MAX_LEN - len) sp_raise_cls("NoMemoryError", "failed to allocate memory");
        size_t need = len + avail + 1;
        if (need > SP_COLD_STR_MAX_LEN) need = SP_COLD_STR_MAX_LEN;
        size_t nc = cap <= SP_COLD_STR_MAX_LEN / 2 ? cap * 2 : SP_COLD_STR_MAX_LEN;
        while (nc < need) nc = nc <= SP_COLD_STR_MAX_LEN / 2 ? nc * 2 : SP_COLD_STR_MAX_LEN;
        char *nb = sp_str_alloc(nc);
        memcpy(nb, buf, len);
        buf = nb; cap = nc;
      }
      (void)sp_io_enter(f);
      size_t got = sp_io_take(f, buf + len, avail);
      sp_io_leave(f);
      len += got;
      if (got == 0) break;
    }
  }
  if (len >= cap / 2) {
    buf[len] = 0;
    sp_str_set_len(buf, len);
    return buf;
  }
  char *r = sp_str_alloc(len);
  if (len) memcpy(r, buf, len);
  r[len] = 0;
  sp_str_set_len(r, len);
  return r;
}

const char *sp_file_read(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  FILE *f = sp_fopen_waits(path, "r");
  if (!f) {
    if (errno == EISDIR) {
      sp_raise_cls("Errno::EISDIR", sp_sprintf("Is a directory @ io_fread - %s", path));
    }
    sp_file_raise_errno("rb_sysopen", path);
    return &("\xff" "")[1];
  }
  int e = 0;
  const char *r = sp_slurp_stream_err(f, &e);
  fclose(f);
  if (e) {
    if (e == EISDIR) sp_raise_cls("Errno::EISDIR", sp_sprintf("Is a directory @ io_fread - %s", path));
    errno = e;
    sp_file_raise_errno("io_fread", path);
  }
  /* a file's text has the default external encoding */
  if (sp_enc_default_ext_bin) sp_str_mark_binary((char *)r);
  return r;
}

sp_Time sp_filev_atime(const char *path) {SP_GC_ROOT_STR(path);
  if (!path) { sp_raise_cls("TypeError", "no implicit conversion of nil into String"); return (sp_Time){0, 0, 0}; }
  struct stat st;
  if (stat(path, &st) == -1) {
    sp_file_raise_errno("rb_file_s_atime", path);
    return (sp_Time){0, 0, 0};
  }
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  return (sp_Time){(int64_t)st.st_atimespec.tv_sec, (int32_t)st.st_atimespec.tv_nsec, 0};
#else
  return (sp_Time){(int64_t)st.st_atim.tv_sec, (int32_t)st.st_atim.tv_nsec, 0};
#endif
}
sp_Time sp_filev_ctime(const char *path) {SP_GC_ROOT_STR(path);
  if (!path) { sp_raise_cls("TypeError", "no implicit conversion of nil into String"); return (sp_Time){0, 0, 0}; }
  struct stat st;
  if (stat(path, &st) == -1) {
    sp_file_raise_errno("rb_file_s_ctime", path);
    return (sp_Time){0, 0, 0};
  }
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  return (sp_Time){(int64_t)st.st_ctimespec.tv_sec, (int32_t)st.st_ctimespec.tv_nsec, 0};
#else
  return (sp_Time){(int64_t)st.st_ctim.tv_sec, (int32_t)st.st_ctim.tv_nsec, 0};
#endif
}
sp_Time sp_filev_mtime(const char *path) {SP_GC_ROOT_STR(path);
  if (!path) {
    sp_raise_cls("TypeError", "no implicit conversion of nil into String");
    return (sp_Time){0, 0, 0};
  }
  struct stat st;
  if (stat(path, &st) == -1) {
    sp_file_raise_errno("rb_file_s_mtime", path);
    return (sp_Time){0, 0, 0};
  }
#if defined(__APPLE__)
  return (sp_Time){(int64_t)st.st_mtimespec.tv_sec, (int32_t)st.st_mtimespec.tv_nsec, 0};
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  return (sp_Time){(int64_t)st.st_mtimespec.tv_sec, (int32_t)st.st_mtimespec.tv_nsec, 0};
#else
  /* Linux / others with st_mtim */
  return (sp_Time){(int64_t)st.st_mtim.tv_sec, (int32_t)st.st_mtim.tv_nsec, 0};
#endif
}
sp_Time sp_filev_birthtime(const char *path) {SP_GC_ROOT_STR(path);  /* (#2985) */
  if (!path) { sp_raise_cls("TypeError", "no implicit conversion of nil into String"); return (sp_Time){0, 0, 0}; }
  /* OpenBSD's struct stat keeps the birth time only as the private
     __st_birthtim, so CRuby has no File.birthtime there either: the #else */
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  struct stat st;
  if (stat(path, &st) == -1) sp_file_raise_errno("rb_file_s_birthtime", path);
  return (sp_Time){(int64_t)st.st_birthtimespec.tv_sec, (int32_t)st.st_birthtimespec.tv_nsec, 0};
#elif defined(__linux__) && defined(STATX_BTIME) && !(defined(__ANDROID__) && __ANDROID_API__ < 30)
  /* a statx that fails is the path's Errno (a missing file is ENOENT, as in
     CRuby's rb_file_s_birthtime); only a filesystem that answers without a
     birth time is the NotImplementedError */
  struct statx stx;
  if (statx(AT_FDCWD, path, AT_STATX_SYNC_AS_STAT, STATX_BTIME, &stx) != 0)
    sp_file_raise_errno("rb_file_s_birthtime", path);
  if (stx.stx_mask & STATX_BTIME)
    return (sp_Time){(int64_t)stx.stx_btime.tv_sec, (int32_t)stx.stx_btime.tv_nsec, 0};
  sp_raise_cls("NotImplementedError", "birthtime() function is unimplemented on this filesystem");
  return (sp_Time){0, 0, 0};
#elif defined(_WIN32)
  /* the creation time Windows keeps (lib/win32's struct stat) */
  struct stat st;
  if (stat(path, &st) == -1) sp_file_raise_errno("rb_file_s_birthtime", path);
  return (sp_Time){(int64_t)st.st_birthtim.tv_sec, (int32_t)st.st_birthtim.tv_nsec, 0};
#else
  sp_raise_cls("NotImplementedError", "birthtime() function is unimplemented");
  return (sp_Time){0, 0, 0};
#endif
}
sp_int sp_process_getpriority(sp_int which, sp_int who) {  /* (#3046) */
  errno = 0;
  int r = getpriority((int)which, (id_t)who);
  if (r == -1 && errno != 0)
    sp_raise_cls(errno == EINVAL ? "Errno::EINVAL" : (errno == ESRCH ? "Errno::ESRCH" : "SystemCallError"),
                 strerror(errno));
  return (sp_int)r;
}
sp_IntArray *sp_process_groups(void) {  /* (#3046) */
  sp_IntArray *a = sp_IntArray_new();
  int n = getgroups(0, NULL);
  if (n <= 0) return a;
  gid_t *buf = (gid_t *)malloc(sizeof(gid_t) * (size_t)n);
  if (!buf) return a;
  n = getgroups(n, buf);
  for (int i = 0; i < n; i++) sp_IntArray_push(a, (sp_int)buf[i]);
  free(buf);
  return a;
}

/* Process.getrlimit / Process.setrlimit. `name` is the Symbol's or
   String's text, NULL for another value (spinel_rt.h reads it). */
static const struct { const char *name; int id; } sp_rlimit_names[] = {
#ifdef RLIMIT_AS
  { "AS", RLIMIT_AS },
#endif
#ifdef RLIMIT_CORE
  { "CORE", RLIMIT_CORE },
#endif
#ifdef RLIMIT_CPU
  { "CPU", RLIMIT_CPU },
#endif
#ifdef RLIMIT_DATA
  { "DATA", RLIMIT_DATA },
#endif
#ifdef RLIMIT_FSIZE
  { "FSIZE", RLIMIT_FSIZE },
#endif
#ifdef RLIMIT_MEMLOCK
  { "MEMLOCK", RLIMIT_MEMLOCK },
#endif
#ifdef RLIMIT_MSGQUEUE
  { "MSGQUEUE", RLIMIT_MSGQUEUE },
#endif
#ifdef RLIMIT_NICE
  { "NICE", RLIMIT_NICE },
#endif
#ifdef RLIMIT_NOFILE
  { "NOFILE", RLIMIT_NOFILE },
#endif
#ifdef RLIMIT_NPROC
  { "NPROC", RLIMIT_NPROC },
#endif
#ifdef RLIMIT_NPTS
  { "NPTS", RLIMIT_NPTS },
#endif
#ifdef RLIMIT_RSS
  { "RSS", RLIMIT_RSS },
#endif
#ifdef RLIMIT_RTPRIO
  { "RTPRIO", RLIMIT_RTPRIO },
#endif
#ifdef RLIMIT_RTTIME
  { "RTTIME", RLIMIT_RTTIME },
#endif
#ifdef RLIMIT_SBSIZE
  { "SBSIZE", RLIMIT_SBSIZE },
#endif
#ifdef RLIMIT_SIGPENDING
  { "SIGPENDING", RLIMIT_SIGPENDING },
#endif
#ifdef RLIMIT_STACK
  { "STACK", RLIMIT_STACK },
#endif
};

extern sp_Bigint *sp_bigint_new_u64(uint64_t v);
extern int sp_bigint_mag_u64(sp_Bigint *b, uint64_t *out);
static int sp_rlimit_lookup(const char *name, int *id);
static void sp_rlimit_name_nul(sp_RbVal v, const char *name);

/* rlimit_resource_type in CRuby's process.c */
static int sp_rlimit_resource(sp_RbVal v, const char *name) {
  if (name) {
    int id;
    sp_rlimit_name_nul(v, name);
    size_t n = sp_str_byte_len(name);
    if (strlen(name) == n && sp_rlimit_lookup(name, &id)) return id;
    /* a Symbol with an ASCII name is US-ASCII, escaped as bytes like a
       binary String */
    int bin = 1;
    if (sp_rbval_is_string(v)) bin = sp_str_is_binary(name);
    else for (size_t i = 0; i < n && bin; i++) bin = (unsigned char)name[i] < 0x80;
    const char *q = sp_str_quote_unprintable(name, n, bin);
    SP_GC_ROOT_STR(q);
    sp_raise_cls("ArgumentError", sp_sprintf("invalid resource name: %s", q));
  }
  sp_int r = sp_poly_arg_int(v);
  if ((int64_t)r > INT_MAX || (int64_t)r < INT_MIN)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'",
                                          (long long)r, r < 0 ? "small" : "big"));
  return (int)r;
}

static int sp_rlimit_lookup(const char *name, int *id) {
  for (size_t i = 0; i < sizeof sp_rlimit_names / sizeof sp_rlimit_names[0]; i++)
    if (strcmp(name, sp_rlimit_names[i].name) == 0) { *id = sp_rlimit_names[i].id; return 1; }
  return 0;
}

/* Does `rlimit_<lower>`, an option key of spawn, name a resource of this machine (lower case only, as CRuby reads it)? */
int sp_rlimit_option_known(const char *lower) {
  char up[32];
  size_t n = strlen(lower);
  if (n == 0 || n >= sizeof up) return 0;
  for (size_t i = 0; i < n; i++) {
    if (lower[i] < 'a' || lower[i] > 'z') return 0;
    up[i] = (char)(lower[i] - 'a' + 'A');
  }
  up[n] = 0;
  int id;
  return sp_rlimit_lookup(up, &id);
}

/* Process::RLIMIT_<name>, and defined?(Process::RLIMIT_<name>) */
sp_int sp_process_rlimit_id(const char *name) {
  int id;
  if (!sp_rlimit_lookup(name, &id))
    sp_raise_cls("NameError", sp_sprintf("uninitialized constant Process::RLIMIT_%s", name));
  return id;
}
int sp_process_rlimit_defined(const char *name) {
  int id;
  return sp_rlimit_lookup(name, &id);
}
int sp_process_rlimit_entry(size_t idx, const char **name, int *id) {
  if (idx >= sizeof sp_rlimit_names / sizeof sp_rlimit_names[0]) return 0;
  *name = sp_rlimit_names[idx].name;
  *id = sp_rlimit_names[idx].id;
  return 1;
}

/* the clocks of some platforms' <time.h>: CLOCK_MONOTONIC_RAW on Linux
   and macOS, the rest on macOS */
static const struct { const char *name; int id; } sp_clock_names[] = {
#ifdef CLOCK_MONOTONIC_RAW
  { "MONOTONIC_RAW", CLOCK_MONOTONIC_RAW },
#endif
#ifdef CLOCK_MONOTONIC_RAW_APPROX
  { "MONOTONIC_RAW_APPROX", CLOCK_MONOTONIC_RAW_APPROX },
#endif
#ifdef CLOCK_UPTIME_RAW
  { "UPTIME_RAW", CLOCK_UPTIME_RAW },
#endif
#ifdef CLOCK_UPTIME_RAW_APPROX
  { "UPTIME_RAW_APPROX", CLOCK_UPTIME_RAW_APPROX },
#endif
  { NULL, 0 }
};
static int sp_clock_lookup(const char *name, int *id) {
  for (size_t i = 0; sp_clock_names[i].name; i++)
    if (strcmp(name, sp_clock_names[i].name) == 0) { *id = sp_clock_names[i].id; return 1; }
  return 0;
}

/* Process::CLOCK_<name>, and defined?(Process::CLOCK_<name>), for those */
sp_int sp_process_clock_id(const char *name) {
  int id;
  if (!sp_clock_lookup(name, &id))
    sp_raise_cls("NameError", sp_sprintf("uninitialized constant Process::CLOCK_%s", name));
  return id;
}
int sp_process_clock_defined(const char *name) {
  int id;
  return sp_clock_lookup(name, &id);
}

/* StringValueCStr's check on a String name */
static void sp_rlimit_name_nul(sp_RbVal v, const char *name) {
  if (sp_rbval_is_string(v) && memchr(name, 0, sp_str_byte_len(name)))
    sp_raise_cls("ArgumentError", "string contains null byte");
}

/* rlimit_resource_value in CRuby's process.c */
static rlim_t sp_rlimit_value(sp_RbVal v, const char *name) {
  if (name) {
    sp_rlimit_name_nul(v, name);
    if (strcmp(name, "INFINITY") == 0) return RLIM_INFINITY;
#ifdef RLIM_SAVED_MAX
    if (strcmp(name, "SAVED_MAX") == 0) return RLIM_SAVED_MAX;
    if (strcmp(name, "SAVED_CUR") == 0) return RLIM_SAVED_CUR;
#endif
    /* CRuby's rb_raise refuses the NUL when it formats the message */
    if (memchr(name, 0, sp_str_byte_len(name))) sp_raise_cls("ArgumentError", "string contains null byte");
    sp_raise_cls("ArgumentError", sp_sprintf("invalid resource value: %s", name));
  }
  if (v.tag == SP_TAG_INT) return (rlim_t)(uint64_t)(int64_t)v.v.i;
  if (v.tag == SP_TAG_NIL) sp_raise_nil_to_int(1);
  /* CRuby's NUM2RLIM: NUM2ULONG for an unsigned long rlim_t (glibc),
     NUM2ULL for an unsigned long long one (macOS), NUM2LONG or NUM2LL for
     a signed one (FreeBSD) */
  int ul = _Generic((rlim_t)0, unsigned long: 1, long: 1, default: 0);
  if ((rlim_t)-1 < 0) {
    if (v.tag == SP_TAG_FLT) {
      double d = v.v.f;
      if (d < 9223372036854775808.0 && d >= -9223372036854775808.0) return (rlim_t)(long long)d;
      const char *of = ul ? "integer" : "long long";
      if (!isfinite(d))
        sp_raise_cls("RangeError", sp_sprintf("float %s out of range of %s",
                                              isnan(d) ? "NaN" : d > 0 ? "Inf" : "-Inf", of));
      sp_raise_cls("RangeError", sp_sprintf("float %-.10g out of range of %s", d, of));
    }
    if (v.tag == SP_TAG_BIGINT) {
      uint64_t u;
      int neg = sp_bigint_sign((sp_Bigint *)v.v.p) < 0;
      if (!sp_bigint_mag_u64((sp_Bigint *)v.v.p, &u) || u > (uint64_t)INT64_MAX + (neg ? 1 : 0))
        sp_raise_cls("RangeError", sp_sprintf("bignum too big to convert into '%s'", ul ? "long" : "long long"));
      return neg ? (rlim_t)(-(long long)(u - 1) - 1) : (rlim_t)u;
    }
    return (rlim_t)(int64_t)sp_poly_arg_int(v);
  }
  if (v.tag == SP_TAG_FLT) {
    double d = v.v.f;
    double hi = ul ? (double)ULONG_MAX + 1.0 : 18446744073709551616.0;
    double lo = ul ? (double)LONG_MIN : (double)LLONG_MIN;
    if (d < hi && (d > lo - 1.0 || (lo - 1.0 == lo && d >= lo)))
      return d >= 0 ? (rlim_t)d : (rlim_t)(long long)d;
    const char *of = ul ? "integer" : "unsigned long long";
    if (!isfinite(d))
      sp_raise_cls("RangeError", sp_sprintf("float %s out of range of %s",
                                            isnan(d) ? "NaN" : d > 0 ? "Inf" : "-Inf", of));
    sp_raise_cls("RangeError", sp_sprintf("float %-.10g out of range of %s", d, of));
  }
  if (v.tag == SP_TAG_BIGINT) {
    const char *tn = ul ? "unsigned long" : "unsigned long long";
    uint64_t max = ul ? (uint64_t)ULONG_MAX : UINT64_MAX;
    uint64_t neg_max = (ul ? (uint64_t)LONG_MAX : (uint64_t)INT64_MAX) + 1;
    uint64_t u;
    if (!sp_bigint_mag_u64((sp_Bigint *)v.v.p, &u) || u > max)
      sp_raise_cls("RangeError", sp_sprintf("bignum too big to convert into '%s'", tn));
    if (sp_bigint_sign((sp_Bigint *)v.v.p) >= 0) return (rlim_t)u;
    if (u > neg_max)
      sp_raise_cls("RangeError", sp_sprintf("bignum out of range of %s", tn));
    return (rlim_t)(0 - u);
  }
  return (rlim_t)(uint64_t)(int64_t)sp_poly_arg_int(v);
}

static sp_RbVal sp_rlimit_box(rlim_t v) {
  if ((uint64_t)v > (uint64_t)INTPTR_MAX) return sp_box_bigint(sp_bigint_new_u64((uint64_t)v));
  return sp_box_int((sp_int)v);
}

/* Process::RLIM_INFINITY (0), RLIM_SAVED_MAX (1), RLIM_SAVED_CUR (2) */
sp_RbVal sp_process_rlim_const(int k) {
#ifdef RLIM_SAVED_MAX
  if (k == 1) return sp_rlimit_box(RLIM_SAVED_MAX);
  if (k == 2) return sp_rlimit_box(RLIM_SAVED_CUR);
#else
  if (k)
    sp_raise_cls("NameError", k == 1 ? "uninitialized constant Process::RLIM_SAVED_MAX"
                                     : "uninitialized constant Process::RLIM_SAVED_CUR");
#endif
  return sp_rlimit_box(RLIM_INFINITY);
}
/* IO::SEEK_DATA (0) and SEEK_HOLE (1), and whether this system has them */
int sp_File_seek_defined(int hole) {
  (void)hole;
#if defined(SEEK_DATA) && defined(SEEK_HOLE)
  return 1;
#else
  return 0;
#endif
}
sp_int sp_File_seek_const(int hole) {
#if defined(SEEK_DATA) && defined(SEEK_HOLE)
  return hole ? SEEK_HOLE : SEEK_DATA;
#else
  sp_raise_cls("NameError", hole ? "uninitialized constant IO::SEEK_HOLE" : "uninitialized constant IO::SEEK_DATA");
  return 0;
#endif
}
int sp_process_rlim_defined(int k) {
#ifdef RLIM_SAVED_MAX
  (void)k;
  return 1;
#else
  return k == 0;
#endif
}

/* Process.getpgid, setpgid and setsid: the system calls, with CRuby's
   Errno (its message is strerror alone) where one fails. */
sp_int sp_process_getpgid(sp_int pid) {
  pid_t r = getpgid((pid_t)pid);
  if (r < 0) { int e = errno; sp_raise_cls(sp_errno_class_name(e), strerror(e)); }
  return (sp_int)r;
}
sp_int sp_process_setpgid(sp_int pid, sp_int pgid) {
  if (setpgid((pid_t)pid, (pid_t)pgid) < 0) { int e = errno; sp_raise_cls(sp_errno_class_name(e), strerror(e)); }
  return 0;
}
sp_int sp_process_setsid(void) {
  pid_t r = setsid();
  if (r < 0) { int e = errno; sp_raise_cls(sp_errno_class_name(e), strerror(e)); }
  return (sp_int)r;
}
sp_int sp_process_getsid(sp_int pid) {
  pid_t r = getsid((pid_t)pid);
  if (r < 0) { int e = errno; sp_raise_cls(sp_errno_class_name(e), strerror(e)); }
  return (sp_int)r;
}

/* Process.setproctitle writes the title over the memory of the command
   line, the strings of argv and the environment strings after them, as
   CRuby does where the system has no setproctitle(3) (missing/setproctitle.c):
   ps reads that memory. sp_proctitle_init runs first in main and copies the
   strings of argv and environ out of it, so that $0, ARGV and ENV keep
   theirs. A title is cut to 1023 bytes (CRuby's buffer) and to what the
   memory holds; the rest of the strings of argv is zeroed, as in CRuby, so
   that ps shows the title alone. Process.argv0 is argv[0] as the program
   started. A library (--ext-init) has no main of its own: the title is
   left alone and argv0 is empty. */
static char *sp_title_mem;
static size_t sp_title_argv_len, sp_title_len;
static const char *sp_title_argv0 = "";
void sp_proctitle_init(int argc, char **argv) {
  extern char **environ;
  if (argc <= 0 || !argv || !argv[0]) return;
  char *last = NULL;
  for (int i = 0; i < argc; i++)
    if (!last || last + 1 == argv[i]) last = argv[i] + strlen(argv[i]);
  char *last_env = last;
  int n = 0;
  for (; environ && environ[n]; n++)
    if (last_env + 1 == environ[n]) last_env = environ[n] + strlen(environ[n]);
  sp_title_mem = argv[0];
  sp_title_argv_len = (size_t)(last - argv[0]);
  sp_title_len = (size_t)(last_env - argv[0]);
  sp_title_argv0 = strdup(argv[0]);
  for (int i = 0; i < argc; i++) argv[i] = strdup(argv[i]);
  char **env = (char **)calloc((size_t)n + 1, sizeof *env);
  if (!env) return;
  for (int i = 0; i < n; i++) env[i] = strdup(environ[i]);
  environ = env;
}
sp_RbVal sp_process_setproctitle(sp_String *h) {
  /* h: the String, or what its to_str answered (the emitter converts), which is what CRuby answers too */
  SP_GC_ROOT(h);
  const char *t = h->data;
  if (memchr(t, 0, (size_t)h->len))
    sp_raise_cls("ArgumentError", "string contains null byte");
  if (sp_title_len) {
    size_t len = (size_t)h->len;
    if (len > 1023) len = 1023;
    size_t n = len < sp_title_len ? len : sp_title_len - 1;
    memcpy(sp_title_mem, t, n);
    sp_title_mem[n] = 0;
    size_t pad = len > sp_title_argv_len ? sp_title_len : sp_title_argv_len;
    for (size_t i = n + 1; i < pad; i++) sp_title_mem[i] = 0;
  }
#ifdef __FreeBSD__
  /* ps there reads the kernel's copy, not this memory. The kernel takes a
     title that fits in kern.ps_arg_cache_limit with its 12-byte struct
     pargs header and the NUL, and drops a longer one */
  if (sp_title_len) {   /* (0 in an --ext-init library: the host's title is the host's) */
    unsigned long lim = 256; size_t ll = sizeof lim;   /* the sysctl is a u_long */
    if (sysctlbyname("kern.ps_arg_cache_limit", &lim, &ll, NULL, 0) != 0 || lim < 14) lim = 256;
    if (lim > 4096) lim = 4096;
    setproctitle("-%.*s", (int)(lim - 13), t);
  }
#endif
#ifdef __OpenBSD__
  /* ps there reads the kernel's copy too, not this memory: setproctitle(3) shows "<program>: <title>", as it
     does for CRuby, which passes the whole String to it (libc cuts a title at its own buffer) */
  if (sp_title_len) setproctitle("%.*s", (int)h->len, t);
#endif
  return sp_box_obj(h, SP_BUILTIN_STRBUF);
}
void sp_proctitle_set_argv0(const char *s) { sp_title_argv0 = s ? s : ""; }
const char *sp_process_argv0(void) { return sp_env_str(sp_title_argv0); }

sp_PolyArray *sp_process_getrlimit_at(sp_RbVal res, const char *name) {
  SP_GC_ROOT_RBVAL(res);
  struct rlimit rl;
  if (getrlimit(sp_rlimit_resource(res, name), &rl) < 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - getrlimit", strerror(e)));
  }
  sp_PolyArray *a = sp_PolyArray_new_cap(2);
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_rlimit_box(rl.rlim_cur));
  sp_PolyArray_push(a, sp_rlimit_box(rl.rlim_max));
  return a;
}

/* proc_setrlimit in CRuby's process.c: spinel_rt.h converts the soft
   limit, then the hard limit, then the resource */
unsigned long long sp_process_rlimit_value(sp_RbVal v, const char *name) {
  SP_GC_ROOT_RBVAL(v);
  return (unsigned long long)sp_rlimit_value(v, name);
}
int sp_process_rlimit_resource(sp_RbVal v, const char *name) {
  SP_GC_ROOT_RBVAL(v);
  return sp_rlimit_resource(v, name);
}
void sp_process_setrlimit_ids(int res, unsigned long long cur, unsigned long long max) {
  struct rlimit rl;
  rl.rlim_cur = (rlim_t)cur;
  rl.rlim_max = (rlim_t)max;
  if (setrlimit(res, &rl) < 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - setrlimit", strerror(e)));
  }
}

sp_int sp_file_size(const char *path) {SP_GC_ROOT_STR(path);
  if (!path) {
    sp_raise_cls("TypeError", "no implicit conversion of nil into String");
    return 0;
  }
  struct stat st;
  if (stat(path, &st) == -1) {
    sp_file_raise_errno("rb_file_s_size", path);
    return 0;
  }
  /* off_t (typically 64-bit) into sp_int (intptr_t -> 32-bit on a 32-bit
     build): guard the narrowing, as spinel does for int arithmetic. */
  if ((off_t)(sp_int)st.st_size != st.st_size) {
    sp_raise_cls("RangeError", "file size out of range for Integer");
    return 0;
  }
  return (sp_int)st.st_size;
}

sp_IntArray *sp_file_binread_bytes(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  if (sp_file_directory(path)) {
    sp_raise_cls("Errno::EISDIR", sp_sprintf("Is a directory @ io_fread - %s", path));
  }
  FILE *f = sp_fopen_waits(path, "rb");
  sp_IntArray *a = sp_IntArray_new();
  if (!f) {
    sp_file_raise_errno("rb_sysopen", path);
    return a;
  }
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  unsigned char *buf = (unsigned char *)malloc(sz > 0 ? (size_t)sz : 1);
  if (buf && sz > 0) {
    /* Use fread's actual byte count, not the raw file size -- a
       partial read otherwise pushes uninitialized memory. */
    size_t r = SP_SIG_BLOCKING(fread(buf, 1, (size_t)sz, f));
    for (size_t i = 0; i < r; i++) sp_IntArray_push(a, (sp_int)buf[i]);
  }
  free(buf);
  fclose(f);
  return a;
}

/* ---- more cold helpers: string/File/Dir/poly-combinatorics/misc ---- */

/* String#sum: the byte checksum modulo 2**bits (bits <= 0 or >= 64 leaves the
   sum untruncated, like CRuby). The typed emitter inlines this same loop; the
   boxed receiver reaches it through sp_poly_sum. */
sp_int sp_str_sum_bits(const char *s, sp_int bits) {
  if (!s) sp_nil_recv("sum");
  sp_int acc = 0;
  size_t bl = sp_str_byte_len(s);   /* every byte, a NUL included (#4527) */
  for (size_t i = 0; i < bl; i++) acc += (unsigned char)s[i];
  return (bits <= 0 || bits >= (sp_int)(sizeof(sp_int) * 8)) ? acc : (acc & ((((sp_int)1) << bits) - 1));
}

const char *sp_str_splice_at(const char *s, sp_int from, sp_int n, const char *val, int range_form) {
  SP_GC_ROOT_STR(s);
  SP_GC_ROOT_STR(val);
  if (!s) s = sp_str_empty;
  if (!val) val = sp_str_empty;
  size_t bl;
  int fixed = sp_str_fixed_width(s, &bl);
  sp_int len;
  if (fixed) {
    len = (sp_int)bl;
  } else {
    bl = sp_str_byte_len(s);
    len = sp_str_length(s);
    if (bl == (size_t)len) fixed = 1;
  }
  if (n < 0) { sp_raise_cls("IndexError", sp_sprintf("negative length %lld", (long long)n)); return s; }
  sp_int from0 = from;
  if (from < 0) from += len;
  if (from < 0 || from > len) {
    if (range_form) sp_raise_cls("RangeError", sp_sprintf("%lld out of range", (long long)from0));
    else sp_raise_cls("IndexError", sp_sprintf("index %lld out of string", (long long)from0));
    return s;
  }
  if (n > len - from) n = len - from;
  size_t b0, b1;
  if (fixed || sp_str_is_binary(s)) {
    b0 = (size_t)from;
    b1 = b0 + (size_t)n;
  } else if (from == len) {
    b0 = bl;
    b1 = bl;
  } else {
    size_t bp = 0;
    sp_int rem = from;
    while (rem > 0 && bp < bl) { bp += sp_utf8_unit_len(s + bp, bl - bp); rem--; }
    b0 = bp;
    if (from + n == len) {
      b1 = bl;
    } else {
      rem = n;
      while (rem > 0 && bp < bl) { bp += sp_utf8_unit_len(s + bp, bl - bp); rem--; }
      b1 = bp;
    }
  }
  size_t vlen = sp_str_byte_len(val);
  size_t tlen = bl - b1;
  int sb = sp_str_is_binary(s);
  int vb = sp_str_is_binary(val);
  int res_bin = sb;
  if (sb != vb) {
    /* Fold encoding across kept slices head = s[0..b0), tail = s[b1..bl), and
       val = val[0..vlen) without inspecting the removed middle s[b0..b1),
       reporting the receiver encoding sb first on incompatibility. */
    res_bin = sp_str_enc_step(sb, s, b0, val, vlen, vb);
    if (res_bin != sb)
      res_bin = sp_str_enc_step(sb, s + b1, tlen, val, vlen, vb);
  }
  if (vlen > SIZE_MAX - b0 || tlen > SIZE_MAX - (b0 + vlen)) {
    sp_raise_cls("ArgumentError", "string sizes too big");
    return s;
  }
  size_t total = b0 + vlen + tlen;
  char *r = sp_str_alloc(total);
  if (b0) memcpy(r, s, b0);
  if (vlen) memcpy(r + b0, val, vlen);
  if (tlen) memcpy(r + b0 + vlen, s + b1, tlen);
  if (res_bin) sp_str_mark_binary(r);
  return r;
}

sp_RbVal sp_poly_replace(sp_RbVal recv, sp_RbVal src);
const char *sp_poly_class_name(sp_RbVal v);   /* lib/sp_poly_cold.c */

static const char *sp_typed_elem_class(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_OBJ: return sp_poly_class_name(v);
    case SP_TAG_INT: case SP_TAG_BIGINT: return "Integer";
    case SP_TAG_FLT: return "Float";
    case SP_TAG_SYM: return "Symbol";
    case SP_TAG_BOOL: return v.v.i ? "true" : "false";
    default: return "Object";
  }
}

SP_NORETURN static void sp_typed_replace_elem_error(sp_RbVal v, const char *kind) {
  char msg[160];
  snprintf(msg, sizeof msg, "cannot store %s into an Array[%s]: a typed array holds one kind of element",
           sp_typed_elem_class(v), kind);
  sp_raise_cls("TypeError", msg);
  abort();
}

/* A typed array replaced from an array of another kind takes each element as
   the boxed []= stores one: its own kind, nil as its nil, an Integer into a
   Float array; any other element raises before the receiver changes. */
static void sp_typed_array_replace_boxed(sp_RbVal recv, sp_RbVal src) { recv = sp_arr_res(recv);
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(src);
  sp_int frozen = recv.cls_id == SP_BUILTIN_INT_ARRAY || recv.cls_id == SP_BUILTIN_SYM_ARRAY ? ((sp_IntArray *)recv.v.p)->frozen
                : recv.cls_id == SP_BUILTIN_FLT_ARRAY ? ((sp_FloatArray *)recv.v.p)->frozen
                : recv.cls_id == SP_BUILTIN_STR_ARRAY ? ((sp_StrArray *)recv.v.p)->frozen
                : ((sp_PtrArray *)recv.v.p)->frozen;
  if (frozen) { sp_raise_frozen_array_at(recv.v.p, recv.cls_id); return; }
  sp_PolyArray *els = sp_PolyArray_new(); SP_GC_ROOT(els);
  sp_poly_replace(sp_box_poly_array(els), src);
  /* an element the typed array cannot hold: it becomes a general Array,
     which takes them all */
  recv = sp_arr_for_store_all(recv, els);
  if (recv.cls_id == SP_BUILTIN_POLY_ARRAY) { sp_poly_replace(recv, sp_box_poly_array(els)); return; }
  switch (recv.cls_id) {
    case SP_BUILTIN_INT_ARRAY: {
      sp_IntArray *st = sp_IntArray_new(); SP_GC_ROOT(st);
      for (sp_int i = 0; i < els->len; i++) {
        sp_RbVal e = els->data[i];
        if (e.tag == SP_TAG_INT) sp_IntArray_push(st, e.v.i);
        else if (e.tag == SP_TAG_NIL) sp_IntArray_push_nil(st);
        else sp_typed_replace_elem_error(e, "Integer");
      }
      sp_IntArray_replace((sp_IntArray *)recv.v.p, st);
      break;
    }
    case SP_BUILTIN_SYM_ARRAY: {
      sp_IntArray *st = sp_IntArray_new(); SP_GC_ROOT(st);
      for (sp_int i = 0; i < els->len; i++) {
        sp_RbVal e = els->data[i];
        if (e.tag == SP_TAG_SYM) sp_IntArray_push(st, e.v.i);
        else sp_typed_replace_elem_error(e, "Symbol");
      }
      sp_IntArray_replace((sp_IntArray *)recv.v.p, st);
      break;
    }
    case SP_BUILTIN_FLT_ARRAY: {
      sp_FloatArray *st = sp_FloatArray_new(); SP_GC_ROOT(st);
      for (sp_int i = 0; i < els->len; i++) {
        sp_RbVal e = els->data[i];
        if (e.tag == SP_TAG_FLT) sp_FloatArray_push(st, e.v.f);
        else if (e.tag == SP_TAG_INT) sp_FloatArray_push(st, (sp_float)e.v.i);
        else if (e.tag == SP_TAG_NIL) sp_FloatArray_push_nil(st);
        else sp_typed_replace_elem_error(e, "Float");
      }
      sp_FloatArray_replace((sp_FloatArray *)recv.v.p, st);
      break;
    }
    case SP_BUILTIN_STR_ARRAY: {
      sp_StrArray *st = sp_StrArray_new(); SP_GC_ROOT(st);
      for (sp_int i = 0; i < els->len; i++) {
        sp_RbVal e = els->data[i];
        if (e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_STRBUF)
          sp_StrArray_push_e(st, (sp_strelem)e.v.p);   /* the handle itself: one String */
        else if (e.tag == SP_TAG_NIL) sp_StrArray_push_e(st, NULL);
        else sp_typed_replace_elem_error(e, "String");
      }
      sp_StrArray_replace((sp_StrArray *)recv.v.p, st);
      break;
    }
    case SP_BUILTIN_PTR_ARRAY: {
      sp_PtrArray *d = (sp_PtrArray *)recv.v.p;
      for (sp_int i = 0; i < els->len; i++) (void)sp_PtrArray_elem_unbox(d, els->data[i]);
      sp_gc_wb((void *)d);
      d->len = 0;
      for (sp_int i = 0; i < els->len; i++) sp_PtrArray_push(d, sp_PtrArray_elem_unbox(d, els->data[i]));
      break;
    }
  }
}

sp_RbVal sp_poly_replace(sp_RbVal recv, sp_RbVal src) {recv = sp_arr_res(recv); src = sp_arr_res(src);SP_GC_ROOT_RBVAL(recv);SP_GC_ROOT_RBVAL(src);
  if (recv.tag != SP_TAG_OBJ) return recv;
  /* String#replace on a shared-mutable handle: swap the buffer contents in
     place, from a plain string box or another handle (#3227). The receiver
     takes the source's encoding as well, as CRuby's replace does. */
  if (recv.cls_id == SP_BUILTIN_STRBUF) {
    sp_String *m = (sp_String *)recv.v.p;
    const char *s2 = sp_rbval_string_bytes(src);
    if (s2) sp_String_replace_enc(m, s2);
    return recv;
  }
  if (src.tag != SP_TAG_OBJ) return recv;
  if (recv.cls_id == SP_BUILTIN_INT_ARRAY && src.cls_id == SP_BUILTIN_INT_ARRAY)
    sp_IntArray_replace((sp_IntArray *)recv.v.p, (sp_IntArray *)src.v.p);
  else if (recv.cls_id == SP_BUILTIN_SYM_ARRAY && src.cls_id == SP_BUILTIN_SYM_ARRAY)
    sp_IntArray_replace((sp_IntArray *)recv.v.p, (sp_IntArray *)src.v.p);
  else if (recv.cls_id == SP_BUILTIN_FLT_ARRAY && src.cls_id == SP_BUILTIN_FLT_ARRAY)
    sp_FloatArray_replace((sp_FloatArray *)recv.v.p, (sp_FloatArray *)src.v.p);
  else if (recv.cls_id == SP_BUILTIN_STR_ARRAY && src.cls_id == SP_BUILTIN_STR_ARRAY)
    sp_StrArray_replace((sp_StrArray *)recv.v.p, (sp_StrArray *)src.v.p);
  else if (recv.cls_id == SP_BUILTIN_PTR_ARRAY && src.cls_id == SP_BUILTIN_PTR_ARRAY) {
    /* a pointer array takes another's elements when they are of its kind (#4486) */
    sp_PtrArray *d = (sp_PtrArray *)recv.v.p, *sa = (sp_PtrArray *)src.v.p;
    if (d->frozen) { sp_raise_frozen_array_at(d, SP_BUILTIN_PTR_ARRAY); return recv; }
    if (d == sa) return recv;
    for (sp_int i = 0; i < sa->len; i++) (void)sp_PtrArray_elem_unbox(d, sp_PtrArray_elem_box(sa, sa->data[i]));
    sp_gc_wb((void *)d);
    d->len = 0;
    for (sp_int i = 0; i < sa->len; i++) sp_PtrArray_push(d, sa->data[i]);
  }
  else if ((recv.cls_id == SP_BUILTIN_INT_ARRAY || recv.cls_id == SP_BUILTIN_SYM_ARRAY ||
            recv.cls_id == SP_BUILTIN_FLT_ARRAY || recv.cls_id == SP_BUILTIN_STR_ARRAY ||
            recv.cls_id == SP_BUILTIN_PTR_ARRAY) &&
           (src.cls_id == SP_BUILTIN_INT_ARRAY || src.cls_id == SP_BUILTIN_SYM_ARRAY ||
            src.cls_id == SP_BUILTIN_FLT_ARRAY || src.cls_id == SP_BUILTIN_STR_ARRAY ||
            src.cls_id == SP_BUILTIN_PTR_ARRAY || src.cls_id == SP_BUILTIN_POLY_ARRAY))
    sp_typed_array_replace_boxed(recv, src);
  else if (recv.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *d = (sp_PolyArray *)recv.v.p;
    if (src.v.p == (void *)d) return recv;
    d->len = 0;
    switch (src.cls_id) {
      case SP_BUILTIN_INT_ARRAY: { sp_IntArray *s = (sp_IntArray *)src.v.p; for (sp_int i = 0; i < s->len; i++) sp_PolyArray_push(d, sp_IntArray_box_elem(s, i)); break; }
      case SP_BUILTIN_SYM_ARRAY: { sp_IntArray *s = (sp_IntArray *)src.v.p; for (sp_int i = 0; i < s->len; i++) sp_PolyArray_push(d, sp_box_sym((sp_sym)s->data[s->start + i])); break; }
      case SP_BUILTIN_FLT_ARRAY: { sp_FloatArray *s = (sp_FloatArray *)src.v.p; for (sp_int i = 0; i < s->len; i++) sp_PolyArray_push(d, sp_FloatArray_box_elem(s, i)); break; }
      case SP_BUILTIN_STR_ARRAY: { sp_StrArray *s = (sp_StrArray *)src.v.p; for (sp_int i = 0; i < s->len; i++) sp_PolyArray_push(d, SP_SEBOX(s->data[i])); break; }
      case SP_BUILTIN_POLY_ARRAY: { sp_PolyArray *s = (sp_PolyArray *)src.v.p; for (sp_int i = 0; i < s->len; i++) sp_PolyArray_push(d, s->data[i]); break; }
      case SP_BUILTIN_PTR_ARRAY: { sp_PtrArray *s = (sp_PtrArray *)src.v.p; for (sp_int i = 0; i < s->len; i++) sp_PolyArray_push(d, sp_PtrArray_elem_box(s, s->data[i])); break; }
      default: break;
    }
  }
  return recv;
}

#define SP_COMB_CAP_MAX ((sp_int)(1 << 20))

static sp_int sp_comb_binom_cap(sp_int n, sp_int k) {
  if (k < 0 || k > n) return 0;
  if (k == 0 || k == n) return 1;
  if (k > n - k) k = n - k;
  uint64_t r = 1;
  for (sp_int i = 1; i <= k; i++) {
    uint64_t num = (uint64_t)(n - k + i);
    if (num > UINT64_MAX / r) return SP_COMB_CAP_MAX;
    r = (r * num) / (uint64_t)i;
    if (r >= (uint64_t)SP_COMB_CAP_MAX) return SP_COMB_CAP_MAX;
  }
  return (sp_int)r;
}

static sp_int sp_comb_perm_cap(sp_int n, sp_int k) {
  if (k < 0 || k > n) return 0;
  uint64_t r = 1;
  for (sp_int i = 0; i < k; i++) {
    uint64_t f = (uint64_t)(n - i);
    if (f > (uint64_t)SP_COMB_CAP_MAX / r) return SP_COMB_CAP_MAX;
    r *= f;
  }
  return (sp_int)r;
}

static sp_int sp_comb_rcomb_cap(sp_int n, sp_int k) {
  if (k < 0) return 0;
  if (k == 0) return 1;
  if (n <= 0) return 0;
  uint64_t un = (uint64_t)n, uk = (uint64_t)k;
  if (un - 1 > (uint64_t)INTPTR_MAX - uk) return SP_COMB_CAP_MAX;
  return sp_comb_binom_cap((sp_int)(un + uk - 1), k);
}

static sp_int sp_comb_rperm_cap(sp_int n, sp_int k) {
  if (k < 0) return 0;
  if (k == 0) return 1;
  if (n <= 0) return 0;
  if (n == 1) return 1;
  uint64_t r = 1;
  for (sp_int i = 0; i < k; i++) {
    if ((uint64_t)n > (uint64_t)SP_COMB_CAP_MAX / r) return SP_COMB_CAP_MAX;
    r *= (uint64_t)n;
  }
  return (sp_int)r;
}

/* Leaf emitter for poly combinatorics: every sp_RbVal in buf is kept alive
   by the caller's rooted src (and acc if base > 0), and Spinel's GC is
   non-moving, so buf needs no per-node GC roots. */
static inline void sp_poly_comb_emit(const sp_RbVal *buf, sp_int total_k, sp_PolyArray *out) {
  sp_PolyArray *cp = sp_PolyArray_new_cap(total_k);
  if (total_k > 0) {
    memcpy(cp->data, buf, sizeof(sp_RbVal) * (size_t)total_k);
    cp->len = total_k;
    sp_gc_wb((void *)cp);
  }
  sp_PolyArray_push(out, sp_box_poly_array(cp));
}

static void sp_poly_comb_go(const sp_RbVal *sdata, sp_int n, sp_int start, sp_int rem,
                            sp_RbVal *buf, sp_int depth, sp_int total_k, sp_PolyArray *out) {
  if (rem == 1) {
    for (sp_int i = start; i < n; i++) {
      buf[depth] = sdata[i];
      sp_poly_comb_emit(buf, total_k, out);
    }
    return;
  }
  for (sp_int i = start; i <= n - rem; i++) {
    buf[depth] = sdata[i];
    sp_poly_comb_go(sdata, n, i + 1, rem - 1, buf, depth + 1, total_k, out);
  }
}

static void sp_poly_rcomb_go(const sp_RbVal *sdata, sp_int n, sp_int start, sp_int rem,
                             sp_RbVal *buf, sp_int depth, sp_int total_k, sp_PolyArray *out) {
  if (rem == 1) {
    for (sp_int i = start; i < n; i++) {
      buf[depth] = sdata[i];
      sp_poly_comb_emit(buf, total_k, out);
    }
    return;
  }
  for (sp_int i = start; i < n; i++) {
    buf[depth] = sdata[i];
    sp_poly_rcomb_go(sdata, n, i, rem - 1, buf, depth + 1, total_k, out);
  }
}

static void sp_poly_perm_go(const sp_RbVal *sdata, sp_int n, sp_int rem, uint8_t *used,
                            sp_RbVal *buf, sp_int depth, sp_int total_k, sp_PolyArray *out) {
  if (rem == 1) {
    for (sp_int i = 0; i < n; i++) {
      if (used[i]) continue;
      buf[depth] = sdata[i];
      sp_poly_comb_emit(buf, total_k, out);
    }
    return;
  }
  for (sp_int i = 0; i < n; i++) {
    if (used[i]) continue;
    used[i] = 1;
    buf[depth] = sdata[i];
    sp_poly_perm_go(sdata, n, rem - 1, used, buf, depth + 1, total_k, out);
    used[i] = 0;
  }
}

static void sp_poly_rperm_go(const sp_RbVal *sdata, sp_int n, sp_int rem,
                             sp_RbVal *buf, sp_int depth, sp_int total_k, sp_PolyArray *out) {
  if (rem == 1) {
    for (sp_int i = 0; i < n; i++) {
      buf[depth] = sdata[i];
      sp_poly_comb_emit(buf, total_k, out);
    }
    return;
  }
  for (sp_int i = 0; i < n; i++) {
    buf[depth] = sdata[i];
    sp_poly_rperm_go(sdata, n, rem - 1, buf, depth + 1, total_k, out);
  }
}

static inline void sp_poly_comb_reserve(sp_PolyArray *out, sp_int est) {
  if (est <= 0 || out->len > INTPTR_MAX - est) return;
  sp_int need = out->len + est;
  if (need > out->cap) {
    if (out->head > 0) SP_ARR_REBASE(out);
    if (need > out->cap) sp_PolyArray_grow_to(out, need);
  }
}

static inline sp_int sp_poly_comb_total_k(sp_int base, sp_int k) {
  if ((uintmax_t)k > SIZE_MAX / sizeof(sp_RbVal) || base > INTPTR_MAX - k) sp_oom_die();
  sp_int total_k = base + k;
  if ((uintmax_t)total_k > SIZE_MAX / sizeof(sp_RbVal)) sp_oom_die();
  return total_k;
}

void sp_poly_combination_recur(sp_PolyArray *src, sp_int start, sp_int k, sp_PolyArray *acc, sp_PolyArray *out) {
  SP_GC_ROOT(src); SP_GC_ROOT(acc); SP_GC_ROOT(out);
  if (!src || !out || k < 0) return;
  sp_int base = acc ? acc->len : 0;
  if (k == 0) {
    sp_poly_comb_emit(base ? acc->data : NULL, base, out);
    return;
  }
  sp_int n = src->len;
  if (start < 0 || start > n || k > n - start) return;
  if (out->frozen) { sp_raise_frozen_array_at(out, SP_BUILTIN_POLY_ARRAY); return; }
  sp_int total_k = sp_poly_comb_total_k(base, k);
  sp_poly_comb_reserve(out, sp_comb_binom_cap(n - start, k));
  sp_RbVal buf_sb[64];
  sp_RbVal *buf = total_k <= 64 ? buf_sb : (sp_RbVal *)malloc(sizeof(sp_RbVal) * (size_t)total_k);
  if (!buf) sp_oom_die();
  if (base > 0) memcpy(buf, acc->data, sizeof(sp_RbVal) * (size_t)base);
  sp_poly_comb_go(src->data, n, start, k, buf, base, total_k, out);
  if (buf != buf_sb) free(buf);
}

void sp_poly_repeated_combination_recur(sp_PolyArray *src, sp_int start, sp_int k, sp_PolyArray *acc, sp_PolyArray *out) {
  SP_GC_ROOT(src); SP_GC_ROOT(acc); SP_GC_ROOT(out);
  if (!src || !out || k < 0) return;
  sp_int base = acc ? acc->len : 0;
  if (k == 0) {
    sp_poly_comb_emit(base ? acc->data : NULL, base, out);
    return;
  }
  sp_int n = src->len;
  if (start < 0 || start >= n) return;
  if (out->frozen) { sp_raise_frozen_array_at(out, SP_BUILTIN_POLY_ARRAY); return; }
  sp_int total_k = sp_poly_comb_total_k(base, k);
  sp_poly_comb_reserve(out, sp_comb_rcomb_cap(n - start, k));
  sp_RbVal buf_sb[64];
  sp_RbVal *buf = total_k <= 64 ? buf_sb : (sp_RbVal *)malloc(sizeof(sp_RbVal) * (size_t)total_k);
  if (!buf) sp_oom_die();
  if (base > 0) memcpy(buf, acc->data, sizeof(sp_RbVal) * (size_t)base);
  sp_poly_rcomb_go(src->data, n, start, k, buf, base, total_k, out);
  if (buf != buf_sb) free(buf);
}

void sp_poly_permutation_recur(sp_PolyArray *src, sp_int k, sp_IntArray *used, sp_PolyArray *acc, sp_PolyArray *out) {
  SP_GC_ROOT(src); SP_GC_ROOT(used); SP_GC_ROOT(acc); SP_GC_ROOT(out);
  if (!src || !out || k < 0) return;
  sp_int base = acc ? acc->len : 0;
  if (k == 0) {
    sp_poly_comb_emit(base ? acc->data : NULL, base, out);
    return;
  }
  sp_int n = src->len;
  if (k > n) return;
  if (out->frozen) { sp_raise_frozen_array_at(out, SP_BUILTIN_POLY_ARRAY); return; }
  sp_int total_k = sp_poly_comb_total_k(base, k);
  uint8_t used_sb[256];
  uint8_t *ubuf = n <= 256 ? used_sb : (uint8_t *)malloc((size_t)n);
  if (!ubuf) sp_oom_die();
  sp_int avail = 0;
  for (sp_int i = 0; i < n; i++) {
    uint8_t u = (uint8_t)(used && i < used->len && used->data[used->start + i] != 0);
    ubuf[i] = u;
    if (!u) avail++;
  }
  if (k > avail) {
    if (ubuf != used_sb) free(ubuf);
    return;
  }
  sp_poly_comb_reserve(out, sp_comb_perm_cap(avail, k));
  sp_RbVal buf_sb[64];
  sp_RbVal *buf = total_k <= 64 ? buf_sb : (sp_RbVal *)malloc(sizeof(sp_RbVal) * (size_t)total_k);
  if (!buf) {
    if (ubuf != used_sb) free(ubuf);
    sp_oom_die();
  }
  if (base > 0) memcpy(buf, acc->data, sizeof(sp_RbVal) * (size_t)base);
  sp_poly_perm_go(src->data, n, k, ubuf, buf, base, total_k, out);
  if (buf != buf_sb) free(buf);
  if (ubuf != used_sb) free(ubuf);
}

void sp_poly_repeated_permutation_recur(sp_PolyArray *src, sp_int k, sp_PolyArray *acc, sp_PolyArray *out) {
  SP_GC_ROOT(src); SP_GC_ROOT(acc); SP_GC_ROOT(out);
  if (!src || !out || k < 0) return;
  sp_int base = acc ? acc->len : 0;
  if (k == 0) {
    sp_poly_comb_emit(base ? acc->data : NULL, base, out);
    return;
  }
  sp_int n = src->len;
  if (n <= 0) return;
  if (out->frozen) { sp_raise_frozen_array_at(out, SP_BUILTIN_POLY_ARRAY); return; }
  sp_int total_k = sp_poly_comb_total_k(base, k);
  sp_poly_comb_reserve(out, sp_comb_rperm_cap(n, k));
  sp_RbVal buf_sb[64];
  sp_RbVal *buf = total_k <= 64 ? buf_sb : (sp_RbVal *)malloc(sizeof(sp_RbVal) * (size_t)total_k);
  if (!buf) sp_oom_die();
  if (base > 0) memcpy(buf, acc->data, sizeof(sp_RbVal) * (size_t)base);
  sp_poly_rperm_go(src->data, n, k, buf, base, total_k, out);
  if (buf != buf_sb) free(buf);
}

int sp_json_kind(sp_RbVal v) { v = sp_arr_res(v);
  if (v.tag != SP_TAG_OBJ) return 0;
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_FLT_ARRAY:
    case SP_BUILTIN_STR_ARRAY: case SP_BUILTIN_SYM_ARRAY:
    case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: return 1;
    case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH:
    case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_STR_POLY_HASH:
    case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_POLY_POLY_HASH:
    case SP_BUILTIN_INT_INT_HASH:
      return 2;
    default: return 0;
  }
}

sp_bool sp_poly_cbi_p(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ) {
    switch (v.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH:
    case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_STR_POLY_HASH:
    case SP_BUILTIN_INT_INT_HASH:
      return FALSE;
    /* (the two kinds that carry the identity mode answer it) */
    case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_POLY_POLY_HASH: {
      extern sp_bool sp_poly_hash_ident(sp_RbVal v);   /* lib/sp_poly_cold.c */
      return sp_poly_hash_ident(v);
    }
    default: break;
    }
  }
  sp_raise_cls("NoMethodError", "undefined method 'compare_by_identity?' for poly");
  return FALSE;
}

/* File.write(path, data): answers the byte count it wrote, measured by the
   same rule that sizes the write, so an embedded NUL in a stringified value
   counts once in both places. */
sp_int sp_file_write(const char *path, const char *data) {SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(data); sp_file_path_nil(path);
  if (sp_file_directory(path)) {
    sp_raise_cls("Errno::EISDIR", sp_sprintf("Is a directory @ rb_sysopen - %s", path));
  }
  FILE *f = sp_fopen_waits(path, "wb");   /* (a FIFO waits for its reader as in File.open) */
  if (!f) {
    sp_file_raise_errno("rb_sysopen", path);
    return 0;
  }
  size_t n = sp_str_byte_len(data);
  /* a short write or a failed close is the write's error, not a count:
     CRuby raises the errno (a full disk is Errno::ENOSPC) */
  size_t w = fwrite(data, 1, n, f);
  int err = (w < n || ferror(f)) ? (errno ? errno : EIO) : 0;
  if (fclose(f) != 0 && !err) err = errno ? errno : EIO;
  if (err) {
    errno = err;
    sp_raise_cls(err == ENOSPC ? "Errno::ENOSPC" : "SystemCallError",
                 sp_sprintf("%s @ rb_sys_fail_on_write - %s", strerror(err), path));
    return 0;
  }
  return (sp_int)w;
}

/* `cmd`: the child's whole standard output, and its wait status in $?. This
   was one popen + one fread of 4095 bytes, which was two things at once:
   the output was cut at 4 KB, and the fread and the pclose behind it sat in
   the kernel on the calling OS worker for as long as the command ran -- a
   worker in a syscall never reaches a safepoint, so every other thread's
   next allocation waited on the command too (#4528). The child is forked
   here with its stdout on a pipe; the read parks on that pipe like any read
   from a pipe does, and the wait is the scheduler's polling one, as
   Kernel#system's is.
   A command line with no shell character runs as its words, with no shell
   (sp_cmdline_shell_p, CRuby's rule): a program that cannot be run raises
   its Errno, as `missing` does under CRuby, where the shell only printed
   "not found" and the answer was "". */
extern const char *sp_errno_class_name(int e);   /* lib/sp_exc.c: the Errno:: class for a C errno */
const char *sp_backtick(const char *cmd) {SP_GC_ROOT_STR(cmd);
  SP_STACK_ASK(2048);
  sp_flush_std_streams();
  int via_shell = sp_cmdline_shell_p(cmd);
  char **words = NULL;
  if (!via_shell) {
    int wn = 0;
    if (!(words = sp_cmdline_words(cmd, &wn))) sp_raise_cls("NoMemoryError", "out of memory");
  }
  /* the program a failed exec names: the first word, "" for a line of none */
  const char *prog = words ? (words[0] ? words[0] : "") : "/bin/sh";
  int fds[2];
  if (sp_io_make_pipe(fds) != 0) { free(words); sp_last_status = -1; return sp_str_empty; }
  int exec_errno = 0;
  int pid = sp_system_start(words ? NULL : cmd, prog, words, NULL, fds[1], fds[0], &exec_errno);
  if (pid <= 0) {
    close(fds[0]); close(fds[1]);
    if (pid == 0 && words) {
      const char *msg = sp_sprintf("%s - %s", strerror(exec_errno), prog);
      free(words);
      sp_raise_cls(sp_errno_class_name(exec_errno), msg);
    }
    free(words);
    return sp_str_empty;
  }
  free(words);
  close(fds[1]);
  size_t cap = 4096, len = 0;
  char *buf = (char *)malloc(cap);
  if (buf) for (;;) {
    if (len + 1 >= cap) {
      char *nb = (char *)realloc(buf, cap * 2);
      if (!nb) break;
      buf = nb; cap *= 2;
    }
    sp_io_wait_fd_readable(fds[0]);
    ssize_t got = SP_SIG_BLOCKING(read(fds[0], buf + len, cap - len - 1));
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    len += (size_t)got;
  }
  close(fds[0]);
  int st = 0;
  { extern int sp_sched_wait_child(int pid, int *status);
    if (sp_sched_wait_child((int)pid, &st) < 0) st = -1; }
  void sp_sig_after_wait(void);
  /* the same wait-status layout sp_system_args leaves in $? */
  sp_last_status = st;
  sp_last_pid = (int)pid;
  char *r = sp_str_alloc(len);
  if (len) memcpy(r, buf, len);
  r[len] = 0;
  sp_str_set_len(r, len);
  if (sp_enc_default_ext_bin) sp_str_mark_binary(r);
  free(buf);
  /* the signals recorded in the wait run once the output is a String and
     the buffer is freed: a trap that raises leaves nothing behind */
  SP_GC_ROOT_STR(r);
  sp_sig_after_wait();
  return r;
}

static const char *sp_file_basename_raw(const char *path);
const char *sp_file_basename(const char *path) { sp_file_path_check(path); int enc = sp_str_encoding_mode_of(path); return sp_path_part(sp_file_basename_raw(path), enc); }
static const char *sp_file_basename_raw(const char *path) {SP_GC_ROOT_STR(path);
  /* CRuby: trailing separators are ignored ("/a/b/" -> "b"); an all-separator
     path is "/" (#2784). */
  size_t end = strlen(path);
  while (end > 0 && path[end - 1] == '/') end--;
  if (end == 0) {
    if (path[0] == '/') { char *r = sp_str_alloc(1); r[0] = '/'; r[1] = 0; return r; }
    return sp_str_alloc(0);
  }
  size_t start = end;
  while (start > 0 && path[start - 1] != '/') start--;
  /* sp_gc_mark looks at byte[-1] to distinguish heap strings (`\xfe`)
     from literals (`\xff`). A mid-path pointer has whatever byte came
     before it, so return a fresh sp_str_alloc'd copy with the right marker. */
  size_t n = end - start;
  char *buf = sp_str_alloc((sp_int)n);
  memcpy(buf, path + start, n);
  buf[n] = 0;
  return buf;
}
/* The extension of the n-byte name at base: where its last dot is, past the
   dots it leads with (".a", "..", "...a" have none); n when it has none. */
static size_t sp_file_ext_at(const char *base, size_t n) {
  size_t i = 0, e = n;
  while (i < n && base[i] == '.') i++;
  for (; i < n; i++) if (base[i] == '.') e = i;
  return e;
}
/* File.basename(path, suffix): ".*" strips the (non-leading) last extension,
   any other suffix strips a literal tail match (#2774). */
static const char *sp_file_basename2_raw(const char *path, const char *suffix);
const char *sp_file_basename2(const char *path, const char *suffix) {
  sp_file_path_check(path);
  if (suffix && memchr(suffix, '\0', sp_str_byte_len(suffix))) sp_raise_cls("ArgumentError", "string contains null byte");
  int enc = sp_str_encoding_mode_of(path);
  return sp_path_part(sp_file_basename2_raw(path, suffix), enc);
}
static const char *sp_file_basename2_raw(const char *path, const char *suffix) {
  SP_GC_ROOT_STR(path); SP_GC_ROOT_STR(suffix);
  size_t end = strlen(path);
  while (end > 0 && path[end - 1] == '/') end--;
  if (end == 0) {
    if (path[0] == '/') { char *r = sp_str_alloc(1); r[0] = '/'; r[1] = 0; return r; }
    return sp_str_alloc(0);
  }
  size_t start = end;
  while (start > 0 && path[start - 1] != '/') start--;
  size_t n = end - start;
  const char *base = path + start;
  if (suffix && strcmp(suffix, ".*") == 0) n = sp_file_ext_at(base, n);
  else if (suffix && suffix[0]) {
    size_t sl = strlen(suffix);
    if (n > sl && memcmp(base + n - sl, suffix, sl) == 0) n -= sl;
  }
  char *r = sp_str_alloc(n);
  memcpy(r, path + start, n);
  r[n] = 0;
  return r;
}

static const char *sp_file_extname_raw(const char *path);
const char *sp_file_extname(const char *path) { sp_file_path_check(path); int enc = sp_str_encoding_mode_of(path); const char *r = sp_file_extname_raw(path); return *r ? sp_path_part(r, enc) : r; }
static const char *sp_file_extname_raw(const char *path) {SP_GC_ROOT_STR(path);
  /* (the extension is copied out of the path after the copy allocates)
     CRuby: leading-dot files (".bashrc") return "". Trailing-dot
     paths ("foo.") keep the dot since Ruby 2.7. Trailing slashes are
     not part of the name ("x.rb/" is ".rb"). */
  size_t end = strlen(path);
  while (end > 0 && path[end - 1] == '/') end--;
  size_t start = end;
  while (start > 0 && path[start - 1] != '/') start--;
  size_t e = start + sp_file_ext_at(path + start, end - start);
  if (e == end) return sp_str_empty;
  size_t n = end - e;
  char *buf = sp_str_alloc(n);
  memcpy(buf, path + e, n);
  buf[n] = 0;
  return buf;
}

/* `bin`: the names are ASCII-8BIT */
static sp_StrArray *sp_dir_entries_bin(const char *path, int children, int bin) {
  SP_GC_ROOT_STR(path);
  if (!path) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  DIR *d = opendir(path);
  if (!d) sp_file_raise_errno("dir_initialize", path);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    const char *name = e->d_name;
    if (children && name[0] == '.' &&
        (name[1] == 0 || (name[1] == '.' && name[2] == 0))) continue;
    size_t nlen = strlen(name);
    char *copy = sp_str_alloc(nlen);
    memcpy(copy, name, nlen + 1);
    if (bin) sp_str_mark_binary(copy);
    sp_StrArray_push_e(a, sp_String_new_shared(copy));
  }
  closedir(d);
  sp_StrArray_sort_bang(a);
  return a;
}
/* a file's name has the default external encoding, as its text has */
sp_StrArray *sp_dir_entries_impl(const char *path, int children) {
  return sp_dir_entries_bin(path, children, sp_enc_default_ext_bin);
}

/* The rows of a transpose are Arrays; a row that is not is CRuby's TypeError,
   named by the class of what was there. This unit sees the tags alone, so the
   naming is by tag. */
static int sp_transpose_row_p(sp_RbVal rv) { rv = sp_arr_res(rv);
  return rv.tag == SP_TAG_OBJ &&
         (rv.cls_id == SP_BUILTIN_INT_ARRAY || rv.cls_id == SP_BUILTIN_FLT_ARRAY ||
          rv.cls_id == SP_BUILTIN_STR_ARRAY || rv.cls_id == SP_BUILTIN_SYM_ARRAY ||
          rv.cls_id == SP_BUILTIN_POLY_ARRAY || rv.cls_id == SP_BUILTIN_PTR_ARRAY);
}
static const char *sp_transpose_row_class(sp_RbVal rv) {
  switch (rv.tag) {
    case SP_TAG_OBJ: return sp_poly_class_name(rv);
    case SP_TAG_NIL: return "nil";
    case SP_TAG_BOOL: return rv.v.i ? "true" : "false";
    case SP_TAG_INT: return "Integer";
    case SP_TAG_FLT: return "Float";
    case SP_TAG_SYM: return "Symbol";
    default: return "Object";
  }
}
static sp_StrArray *sp_cold_str_array_new_cap(sp_int n) {
  sp_StrArray *a = sp_StrArray_new();
  if (n > SP_STRARR_INLINE) {
    if ((uintmax_t)n > SIZE_MAX / sizeof(sp_strelem)) sp_oom_die();
    sp_strelem *nd = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * (size_t)n);
    if (!nd) sp_oom_die();
    a->data = nd;
    a->cap = n;
    sp_gc_payload_resize(a, 0, sizeof(sp_strelem) * (size_t)n);
  }
  return a;
}

sp_PolyArray *sp_poly_array_transpose(sp_PolyArray *rows) {
  SP_GC_SAVE();
  SP_GC_ROOT(rows);
  if (!rows || rows->len == 0) return sp_PolyArray_new();
  sp_int nrows = rows->len;
  /* Keep typed columns only when all rows have the same representation. */
  sp_int ncols = -1;   /* -1 until the first row fixes it; ragged rows raise (#2979) */
  int16_t kind = 0; /* 0=unknown, SP_BUILTIN_INT_ARRAY, SP_BUILTIN_FLT_ARRAY, SP_BUILTIN_STR_ARRAY */
  int any_nilbits = 0;
  int all_poly = 1;
  sp_RbVal *rdata = rows->data;
  for (sp_int r = 0; r < nrows; r++) {
    sp_RbVal rv = rdata[r];
    /* a row that is no Array is CRuby's TypeError, not a row of nothing */
    if (!sp_transpose_row_p(rv))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_transpose_row_class(rv)));
    sp_int rlen = 0;
    if (rv.cls_id == SP_BUILTIN_INT_ARRAY) {
      sp_IntArray *ia = (sp_IntArray *)rv.v.p;
      rlen = ia->len;
      if (!kind) kind = SP_BUILTIN_INT_ARRAY;
      if (ia->nilbits) any_nilbits = 1;
      all_poly = 0;
    } else if (rv.cls_id == SP_BUILTIN_FLT_ARRAY) {
      sp_FloatArray *fa = (sp_FloatArray *)rv.v.p;
      rlen = fa->len;
      if (!kind) kind = SP_BUILTIN_FLT_ARRAY;
      if (fa->nilbits) any_nilbits = 1;
      all_poly = 0;
    } else if (rv.cls_id == SP_BUILTIN_STR_ARRAY) {
      rlen = ((sp_StrArray *)rv.v.p)->len;
      if (!kind) kind = SP_BUILTIN_STR_ARRAY;
      all_poly = 0;
    } else if (rv.cls_id == SP_BUILTIN_POLY_ARRAY) {
      rlen = ((sp_PolyArray *)rv.v.p)->len;
      if (!kind) kind = SP_BUILTIN_POLY_ARRAY;
    } else if (rv.cls_id == SP_BUILTIN_PTR_ARRAY) {
      rlen = ((sp_PtrArray *)rv.v.p)->len;
      if (!kind) kind = SP_BUILTIN_POLY_ARRAY;
      all_poly = 0;
    } else if (rv.cls_id == SP_BUILTIN_SYM_ARRAY) {
      rlen = ((sp_IntArray *)rv.v.p)->len;
      if (!kind) kind = SP_BUILTIN_POLY_ARRAY;
      all_poly = 0;
    }
    if (kind != rv.cls_id) kind = SP_BUILTIN_POLY_ARRAY;
    if (ncols < 0) ncols = rlen;
    else if (rlen != ncols)
      sp_raise_cls("IndexError", sp_sprintf("element size differs (%lld should be %lld)",
                                            (long long)rlen, (long long)ncols));
  }
  if (ncols <= 0) return sp_PolyArray_new();
  sp_PolyArray *result = sp_PolyArray_new_cap(ncols);
  SP_GC_ROOT(result);
  if (kind == SP_BUILTIN_INT_ARRAY) {
    if (!any_nilbits) {
      const sp_int *rptr_sb[256];
      const sp_int **rptr = nrows <= 256 ? rptr_sb : (const sp_int **)malloc(sizeof(const sp_int *) * (size_t)nrows);
      if (!rptr) sp_oom_die();
      for (sp_int r = 0; r < nrows; r++) {
        sp_IntArray *row = (sp_IntArray *)rdata[r].v.p;
        rptr[r] = row->data + row->start;
      }
      for (sp_int c = 0; c < ncols; c++) {
        sp_IntArray *col = sp_IntArray_new_cap(nrows);
        sp_int *dst = col->data;
        for (sp_int r = 0; r < nrows; r++) dst[r] = rptr[r][c];
        col->len = nrows;
        sp_gc_wb((void *)result);
        result->data[c] = sp_box_obj(col, SP_BUILTIN_INT_ARRAY);
        result->len = c + 1;
      }
      if (rptr != rptr_sb) free(rptr);
    } else {
      for (sp_int c = 0; c < ncols; c++) {
        sp_IntArray *col = sp_IntArray_new_cap(nrows);
        for (sp_int r = 0; r < nrows; r++) {
          sp_IntArray *row = (sp_IntArray *)rdata[r].v.p;
          sp_IntArray_push_o(col, sp_IntArray_oget(row, c));
        }
        sp_gc_wb((void *)result);
        result->data[c] = sp_box_obj(col, SP_BUILTIN_INT_ARRAY);
        result->len = c + 1;
      }
    }
  } else if (kind == SP_BUILTIN_FLT_ARRAY) {
    if (!any_nilbits) {
      const sp_float *rptr_sb[256];
      const sp_float **rptr = nrows <= 256 ? rptr_sb : (const sp_float **)malloc(sizeof(const sp_float *) * (size_t)nrows);
      if (!rptr) sp_oom_die();
      for (sp_int r = 0; r < nrows; r++)
        rptr[r] = ((sp_FloatArray *)rdata[r].v.p)->data;
      for (sp_int c = 0; c < ncols; c++) {
        sp_FloatArray *col = sp_FloatArray_new_cap(nrows);
        sp_float *dst = col->data;
        for (sp_int r = 0; r < nrows; r++) dst[r] = rptr[r][c];
        col->len = nrows;
        sp_gc_wb((void *)result);
        result->data[c] = sp_box_obj(col, SP_BUILTIN_FLT_ARRAY);
        result->len = c + 1;
      }
      if (rptr != rptr_sb) free(rptr);
    } else {
      for (sp_int c = 0; c < ncols; c++) {
        sp_FloatArray *col = sp_FloatArray_new_cap(nrows);
        for (sp_int r = 0; r < nrows; r++) {
          sp_FloatArray *row = (sp_FloatArray *)rdata[r].v.p;
          sp_FloatArray_push_o(col, sp_FloatArray_oget(row, c));
        }
        sp_gc_wb((void *)result);
        result->data[c] = sp_box_obj(col, SP_BUILTIN_FLT_ARRAY);
        result->len = c + 1;
      }
    }
  } else if (kind == SP_BUILTIN_STR_ARRAY) {
    const sp_strelem *rptr_sb[256];
    const sp_strelem **rptr = nrows <= 256 ? rptr_sb : (const sp_strelem **)malloc(sizeof(const sp_strelem *) * (size_t)nrows);
    if (!rptr) sp_oom_die();
    for (sp_int r = 0; r < nrows; r++)
      rptr[r] = ((sp_StrArray *)rdata[r].v.p)->data;
    for (sp_int c = 0; c < ncols; c++) {
      sp_StrArray *col = sp_cold_str_array_new_cap(nrows);
      sp_strelem *dst = col->data;
      for (sp_int r = 0; r < nrows; r++) dst[r] = rptr[r][c];
      col->len = nrows;
      sp_gc_wb((void *)col);
      sp_gc_wb((void *)result);
      result->data[c] = sp_box_obj(col, SP_BUILTIN_STR_ARRAY);
      result->len = c + 1;
    }
    if (rptr != rptr_sb) free(rptr);
  } else if (all_poly) {
    const sp_RbVal *rptr_sb[256];
    const sp_RbVal **rptr = nrows <= 256 ? rptr_sb : (const sp_RbVal **)malloc(sizeof(const sp_RbVal *) * (size_t)nrows);
    if (!rptr) sp_oom_die();
    for (sp_int r = 0; r < nrows; r++)
      rptr[r] = ((sp_PolyArray *)rdata[r].v.p)->data;
    for (sp_int c = 0; c < ncols; c++) {
      sp_PolyArray *col = sp_PolyArray_new_cap(nrows);
      sp_RbVal *dst = col->data;
      for (sp_int r = 0; r < nrows; r++) dst[r] = rptr[r][c];
      col->len = nrows;
      sp_gc_wb((void *)col);
      sp_gc_wb((void *)result);
      result->data[c] = sp_box_obj(col, SP_BUILTIN_POLY_ARRAY);
      result->len = c + 1;
    }
    if (rptr != rptr_sb) free(rptr);
  } else {
    /* Mixed row kinds need boxed columns; read each row in its own
       representation, preserving nils and pointer-array elements. */
    for (sp_int c = 0; c < ncols; c++) {
      sp_PolyArray *col = sp_PolyArray_new_cap(nrows);
      sp_RbVal *dst = col->data;
      for (sp_int r = 0; r < nrows; r++) {
        sp_RbVal rv = rdata[r];
        sp_RbVal val = sp_box_nil();
        if (rv.cls_id == SP_BUILTIN_POLY_ARRAY)
          val = ((sp_PolyArray *)rv.v.p)->data[c];
        else if (rv.cls_id == SP_BUILTIN_INT_ARRAY)
          val = sp_box_oint(sp_IntArray_oget((sp_IntArray *)rv.v.p, c));
        else if (rv.cls_id == SP_BUILTIN_SYM_ARRAY)
          val = sp_box_sym((sp_sym)sp_IntArray_get((sp_IntArray *)rv.v.p, c));
        else if (rv.cls_id == SP_BUILTIN_FLT_ARRAY)
          val = sp_box_ofloat(sp_FloatArray_oget((sp_FloatArray *)rv.v.p, c));
        else if (rv.cls_id == SP_BUILTIN_STR_ARRAY)
          val = SP_SEBOX(((sp_StrArray *)rv.v.p)->data[c]);
        else if (rv.cls_id == SP_BUILTIN_PTR_ARRAY)
          val = sp_PtrArray_get_box((sp_PtrArray *)rv.v.p, c);
        dst[r] = val;
      }
      col->len = nrows;
      sp_gc_wb((void *)col);
      sp_gc_wb((void *)result);
      result->data[c] = sp_box_obj(col, SP_BUILTIN_POLY_ARRAY);
      result->len = c + 1;
    }
  }
  return result;
}

sp_PolyArray *sp_str_chars_poly(const char *s) {SP_GC_ROOT_STR(s);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (!s) sp_nil_recv("chars");
  /* to the recorded byte length, not to the first NUL: a NUL is an ordinary
     character and the ones after it are real (#3473) */
  int bin = sp_str_is_binary(s);
  const char *end = s + sp_str_byte_len(s);
  for (const char *p = s; p < end; ) {
    size_t n = bin ? 1 : sp_utf8_unit_len(p, (size_t)(end - p));
    sp_String *ch = bin ? sp_String_from_cbinstr(p, n) : sp_String_new_inline_len(p, n);
    sp_PolyArray_push(a, sp_box_obj(ch, SP_BUILTIN_STRBUF));
    p += n;
  }
  return a;
}

sp_PolyArray *sp_str_gclusters_poly(const char *s) {SP_GC_ROOT_STR(s);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (!s) sp_nil_recv("grapheme_clusters");
  int bin = sp_str_is_binary(s);
  size_t bl = sp_str_gcluster_end(s, sp_str_byte_len(s));
  for (size_t at = 0; at < bl; ) {
    size_t n = sp_str_gcluster_width(s, bl, at);
    sp_String *g = bin ? sp_String_from_cbinstr(s + at, n) : sp_String_new_inline_len(s + at, n);
    sp_PolyArray_push(a, sp_box_obj(g, SP_BUILTIN_STRBUF));
    at += n;
  }
  return a;
}

/* ---- Native backtrace formatting (spinel --debug) ----
   Moved from spinel_rt.h. The capture itself (backtrace() at raise time)
   stays in the header next to sp_raise_cls; only the cold symbol->Ruby-frame
   formatting lives here. The two flag globals are defined here so the
   debug-build main() (generated TU) and the header callers share one copy. */
#include "sp_execinfo.h"
#ifndef HAVE_EXECINFO_H
/* No execinfo.h: provide no-op shims so the formatting code below compiles
   and links unchanged. backtrace_symbols returns NULL, which the formatter
   treats as "nothing to format" -- the backtrace is simply empty. */
#define backtrace_symbols(buf, n) ((char **)0)
#endif
#include "sp_exc.h"     /* sp_bt_block */
int sp_bt_enabled = 0;          /* set to 1 by debug-build main() */
void *sp_bt_buf[256];           /* frames captured at the last raise */
int sp_bt_n = 0;
const char *sp_bt_srcfile = ""; /* toplevel .rb path, set by debug main() */
const char *const *sp_bt_files = 0;
const sp_bt_block *sp_bt_blocks = 0;
int sp_bt_nblocks = 0;
static int sp_bt_is_runtime(const char *n) {
  static const char *pfx[] = {
    "int_", "str_", "float_", "sym_", "gc_", "bigint", "sprintf", "raise",
    "exc_", "range", "utf8", "oom", "bt_", "backtrace", "caller", "StrArray",
    "IntArray", "FloatArray", "PtrArray", "PolyArray", "Str", "Int", "Float",
    "Hash", "Range", "Complex", "Rational", "Sym", "alloc", "free", "to_s",
    "dup", "new", "pack", "unpack", "regex", "re_",
    /* arithmetic/runtime helpers that can raise and sit between the raise
       and the user frame (ZeroDivisionError via sp_idiv/sp_imod, etc.) */
    "idiv", "imod", "gcd", "fdiv", "ipow", "iclamp", "div_", "mod_",
    /* the trampoline that puts the body on its own stack: runtime, not a
       Ruby frame, and it sits below every frame of the program */
    "main_stack",
    /* exported ORange and boxed-operator helpers (lib/sp_poly_cold.c,
       lib/sp_poly_ops.c): runtime, not Ruby frames */
    "orange_", "poly_",
    /* the body of a required file's load, below the frame its Kernel
       method keeps (spinel_rt.h, sp_Kernel_require) */
    "load_file",
    /* the at_exit drain (lib/sp_exc.c), below a hook's frame */
    "at_exit_",
    /* cold raising/conversion/reflection helpers exported from lib/sp_exc.c
       and lib/sp_poly_cold.c (previously static in spinel_rt.h) */
    "exit_raise", "abort_raise", "ffi_nil_", "poly_nil_nomethod",
    "complex_", "method_unbound_desc", "poly_arg_", "poly_check_str_obj",
    "obj_to_", "file_identical_boxed",
    "bm_arg_mismatch", "slot_store_mismatch", "unbox_big_i", "frange_",
    "stage_recv_", "spaceship_answer", "sort_cmp_failed",
    "poly_div_operand_", "poly_typed_hash_store_miss",
    "ivar_name_check", "cvar_name_check", "syserr_", "poly_exc_", "rbs_",
    "obj_clamp", "poly_clamp", "kernel_fork_", "poly_cmp_eq_",
    "poly_case_eq", "obj_conv", "poly_kernel_rational1",
    /* the helpers a call in a copied block goes through (desugar_cls_side_helpers) */
    "__cls_side_", 0
  };
  static const char *exact[] = {
    "cext_backtrace", "cext_invoke",
    "File_reopen_poly", "catch_tag_of", "throw", "throw_boxed",
    "brk_stack_init", "brk_throw", "proc_return", "cmperr_desc",
    "time_clamped", "cmp_eq_outer", "poly_slice_groups", "poly_Integer_big",
    "srange_cover_poly", "sig_default_handler", 0
  };
  for (int i = 0; pfx[i]; i++) {
    size_t l = strlen(pfx[i]);
    if (strncmp(n, pfx[i], l) == 0) return 1;
  }
  for (int i = 0; exact[i]; i++) {
    if (strcmp(n, exact[i]) == 0) return 1;
  }
  return 0;
}

/* Extract the symbol token from a backtrace_symbols line. Three formats:
     - glibc/Linux: "<module>(<symbol>+0x<off>) [0x<addr>]". The symbol is
       empty for unresolved frames (static or stripped fns) -> skip.
     - macOS:       "<idx> <image> <addr> <symbol> + <off>".
     - libexecinfo (the BSDs): "0x<addr> <<symbol>+0x<off>> at <module>",
       "<???>" for an unresolved frame.
   Returns NULL if it isn't a keepable user frame. Detect Linux by the '('
   that delimits the symbol (the macOS format has none). */
static const char *sp_bt_symbol(const char *line, char *raw, size_t rawcap, int *cold) {
  char sym[256];
  const char *lp = strchr(line, '(');
  const char *lt = (line[0] == '0' && line[1] == 'x') ? strstr(line, " <") : 0;
  if (lt) {                                       /* libexecinfo */
    const char *p = lt + 2;
    const char *end = p;
    while (*end && *end != '+' && *end != '>') end++;
    size_t len = (size_t)(end - p);
    if (len == 0 || len > 250 || *p == '?') return 0;
    memcpy(sym, p, len); sym[len] = 0;
  }
  else if (lp) {                                  /* glibc/Linux paren form */
    const char *p = lp + 1;
    const char *end = p;
    while (*end && *end != '+' && *end != ')') end++;
    size_t len = (size_t)(end - p);
    if (len == 0 || len > 250) return 0;          /* unresolved (static/stripped) */
    memcpy(sym, p, len); sym[len] = 0;
  }
else {                                        /* macOS: "<idx> <image> <addr> <symbol> + <off>" */
    /* The symbol is the token just before the " + <off>" delimiter. Parse
       backward from the last " + " rather than forward from "0x" -- an image
       path containing "0x" (e.g. /path/0x_proj/bin) would otherwise misparse. */
    const char *plus = 0, *q = line;
    while ((q = strstr(q, " + ")) != 0) { plus = q; q += 3; }
    if (!plus) return 0;
    const char *end = plus;
    const char *p = end;
    while (p > line && p[-1] != ' ') p--;          /* back up to the symbol's start */
    size_t len = (size_t)(end - p);
    if (len == 0 || len > 250) return 0;
    memcpy(sym, p, len); sym[len] = 0;
  }
  /* A C identifier has no '.': what follows one is the name the C compiler
     gave a piece it split off the function or a copy it specialized
     (`sp_Foo_s_bar.cold.1` for clang's outlined cold path, `.cold`, `.part.0`,
     `.isra.0`, `.constprop.0` for gcc's), which is still that method's frame.
     Only clang's numbered `.cold.<N>` is a function of its own that the method
     calls, so the method's frame follows it and the caller drops that one.
     gcc's bare `.cold` is the same function's cold blocks placed in another
     section: no call, no extra frame, and the frame below it can be a real
     recursive caller, which must stay. */
  char *dot = strchr(sym, '.');
  if (cold) *cold = dot && strncmp(dot, ".cold.", 6) == 0 && dot[6] >= '0' && dot[6] <= '9';
  if (dot) *dot = 0;
  if (raw && rawcap) snprintf(raw, rawcap, "%s", sym);
  /* The top level runs in the emitted body function, which the compiler
     hands to sp_main_stack_run (see lib/sp_fiber.c). That frame IS `<main>`;
     the C `main` beside it is the trampoline, on the other stack, and an
     unwinder that reaches it would name the same Ruby frame twice. */
  if (strcmp(sym, "main") == 0 || strcmp(sym, "_sp_main_body") == 0)
    return strdup("<main>");
  if (strncmp(sym, "sp_", 3) != 0) return 0;     /* skip non-Spinel frames */
  const char *name = sym + 3;
  if (sp_bt_is_runtime(name)) return 0;
  const char *copy = strstr(name, "__main_");   /* a copy of a top-level def, main's or a class's (tpo_copies) */
  if (copy && (copy == name || copy[-1] == '_')) name = copy + 7;
  /* A required file's top level runs in sp_file_<N>_top:
     CRuby's `<top (required)>`. No method is emitted under that name: a
     top-level `def file_1_top` takes another, as the runtime's sp_file_
     functions reserve the prefix. */
  if (strncmp(name, "file_", 5) == 0) {
    const char *d = name + 5;
    while (*d >= '0' && *d <= '9') d++;
    if (d > name + 5 && strcmp(d, "_top") == 0) return strdup("<top (required)>");
  }
  /* De-mangle sp_<Class>_<method> back to Ruby. A Spinel symbol is a path of
     CamelCase class segments (each from a `::`, joined by `_`) followed by the
     method; the method is the first segment that starts lowercase. A literal
     `s` (what the emitter writes) or `cls` segment marks a singleton method:
       sp_Helper_s_boom            -> Helper.boom
       sp_Helper_cls_boom          -> Helper.boom
       sp_Tep_Url_parse_query      -> Tep::Url#parse_query
       sp_Tep_AuthOAuth2_cls_find  -> Tep::AuthOAuth2.find
       sp_toplevel                 -> toplevel   (top-level method, no class)
     (Method names stay sanitized -- e.g. enabled? is enabled_p; reversing that
     needs the emitted name table, a separate refinement.) */
  const char *mstart = 0;   /* first lowercase-starting segment = the method */
  for (const char *p = name; *p; p++) {
    int seg_start = (p == name) || (p[-1] == '_');
    if (seg_start && *p >= 'a' && *p <= 'z') { mstart = p; break; }
  }
  if (!mstart) return strdup(name);            /* all-uppercase: leave as-is */
  if (mstart == name) {                        /* no class path: top-level */
    if (strncmp(name, "cls_", 4) == 0) return strdup(name + 4);  /* top-level singleton */
    if (strncmp(name, "s_", 2) == 0) return strdup(name + 2);
    return strdup(name);
  }
  char out[256]; size_t o = 0;
  const char *meth; char sep;
  if (strncmp(mstart, "cls_", 4) == 0) { meth = mstart + 4; sep = '.'; }  /* singleton */
  else if (strncmp(mstart, "s_", 2) == 0) { meth = mstart + 2; sep = '.'; }
  else                                 { meth = mstart;     sep = '#'; }  /* instance */
  for (const char *p = name; p < mstart - 1 && o + 2 < sizeof(out); p++) {
    if (*p == '_') { out[o++] = ':'; out[o++] = ':'; }   /* class-path `_` was a `::` */
    else out[o++] = *p;
  }
  if (o + 1 < sizeof(out)) out[o++] = sep;
  size_t ml = strlen(meth);
  if (o + ml < sizeof(out)) { memcpy(out + o, meth, ml); o += ml; }
  out[o] = 0;
  return strdup(out);
}

#if (defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__)) && defined(HAVE_EXECINFO_H)
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#ifndef ElfW
#define ElfW(type) Elf_##type
#endif
/* The address a symbol's st_value is added to for the image whose ELF header is at fbase: the load address of a
   shared object or PIE (ET_DYN), 0 for a non-PIE executable (ET_EXEC), whose st_value is already absolute. */
static uintptr_t sp_bt_load_bias(const void *fbase) {
  const ElfW(Ehdr) *eh = (const ElfW(Ehdr) *)fbase;
  return eh->e_type == ET_DYN ? (uintptr_t)fbase : 0;
}
#if defined(__FreeBSD__) || defined(__OpenBSD__)
#include <paths.h>
/* The program's own absolute path, found at startup before the program can change its working directory. No
   /proc/self/exe here: dladdr names the program as the loader was given it, which may be relative ("./bt") or a bare
   name found through PATH, and the symbolizer runs after the program may have called Dir.chdir. */
static char sp_bt_exe_path[PATH_MAX];
static void sp_bt_exe_find(const char *name) {
  if (!name || !*name) return;
  if (strchr(name, '/')) {
    if (!realpath(name, sp_bt_exe_path)) sp_bt_exe_path[0] = 0;
    return;
  }
  size_t nlen = strlen(name);
  /* execvp's search: an empty component (leading, trailing or doubled colon) is the current directory, and a
     directory or other non-regular file named name is passed over */
  const char *envpath = getenv("PATH");   /* unset: execvp searches _PATH_DEFPATH */
  for (const char *path = envpath ? envpath : _PATH_DEFPATH; path; ) {
    const char *end = strchr(path, ':');
    size_t len = end ? (size_t)(end - path) : strlen(path);
    const char *dir = len ? path : ".";
    size_t dlen = len ? len : 1;
    char cand[PATH_MAX];
    struct stat st;
    if (dlen + 1 + nlen < sizeof cand) {
      memcpy(cand, dir, dlen);
      cand[dlen] = '/';
      memcpy(cand + dlen + 1, name, nlen + 1);
      if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) && access(cand, X_OK) == 0 && realpath(cand, sp_bt_exe_path)) return;
    }
    path = end ? end + 1 : NULL;
  }
  sp_bt_exe_path[0] = 0;
}
static void SP_CONSTRUCTOR sp_bt_exe_init(void) {
  Dl_info di;
  if (dladdr((void *)sp_bt_exe_init, &di)) sp_bt_exe_find(di.dli_fname);
}
#endif
/* The source line of each return address, from the DWARF the debug build
   carries: addr2line reads the program's own file, and the generated C's #line
   directives make the line one of the .rb source. Run once per backtrace, for
   every frame, only under --debug; a build without addr2line, or an address
   without a line, leaves the frame without one (lines[i] stays 0). A return
   address is one past the call, so the call's own line is asked at addr - 1.
   The file of the line goes to files[i] (malloc'd), for sp_bt_block_depth. */
static int sp_bt_c_source(const char *file);
static void sp_bt_lines_ask(void **buf, int n, int *lines, char **files) {
  char exe[1024];
  Dl_info di;
  /* the program's own load address, from a function of it: buf is the
     frames sp_bt_lines has no line for yet, and its first may be any of them */
  if (!dladdr((void *)sp_bt_lines_ask, &di) || !di.dli_fbase) return;
  ssize_t el = readlink("/proc/self/exe", exe, sizeof exe - 1);
  if (el > 0) exe[el] = 0;   /* readlink writes no NUL: end the path before searching it */
#if defined(__FreeBSD__) || defined(__OpenBSD__)
  else if (!sp_bt_exe_path[0] || snprintf(exe, sizeof exe, "%s", sp_bt_exe_path) >= (int)sizeof exe) return;   /* no /proc (the BSDs): the path found at startup */
#else
  else return;
#endif
  if (strchr(exe, '\'')) return;
#ifdef __OpenBSD__
  const char *a2l = "llvm-addr2line";   /* the base system's GNU addr2line is too old to read clang's DWARF 5 */
#else
  const char *a2l = "addr2line";
#endif
  uintptr_t bias = sp_bt_load_bias(di.dli_fbase);
  char cmd[4096];
  int o = snprintf(cmd, sizeof cmd, "%s -i -a -e '%s'", a2l, exe);
  for (int i = 0; i < n && o < (int)sizeof cmd - 32; i++)
    o += snprintf(cmd + o, sizeof cmd - (size_t)o, " 0x%lx", (unsigned long)((uintptr_t)buf[i] - 1 - bias));
  /* (a host without addr2line: the shell's complaint is not the program's
     output, and the frames go without lines, as atos's below) */
  if (o < (int)sizeof cmd - 16) snprintf(cmd + o, sizeof cmd - (size_t)o, " 2>/dev/null");
  FILE *p = popen(cmd, "r");
  if (!p) return;
  /* -i -a: each address is printed as a line "0x...", then one "file:line" for each function inlined at it,
     innermost first. gcc may inline the raise helper of spinel_rt.h into the method that raises: the first entry is
     then the runtime's header, and the frame's line is the one of the .rb source beneath it. */
  char line[2048];
  int idx = -1;
  char *picked = (char *)calloc((size_t)n, 1);
  while (picked && SP_SIG_BLOCKING(fgets(line, sizeof line, p))) {
    size_t ll = strcspn(line, "\n");
    line[ll] = 0;
    if (ll > 2 && line[0] == '0' && line[1] == 'x' && strspn(line + 2, "0123456789abcdef") == ll - 2) {
      if (++idx < n) lines[idx] = 0;   /* answered, if with no line (sp_bt_lines keeps it) */
      continue;
    }
    if (idx < 0 || idx >= n || picked[idx]) continue;
    char *c = strrchr(line, ':');
    if (!(c && c[1] >= '1' && c[1] <= '9')) continue;
    char *f = strndup(line, (size_t)(c - line));
    int c_src = sp_bt_c_source(f);
    if (lines[idx] == 0 || !c_src) {
      lines[idx] = atoi(c + 1);
      if (files) { free(files[idx]); files[idx] = f; f = NULL; }
    }
    free(f);
    if (!c_src) picked[idx] = 1;
  }
  free(picked);
  pclose(p);
}
#elif defined(__APPLE__) && defined(HAVE_EXECINFO_H)
#include <mach-o/dyld.h>
/* The same on macOS through atos, which reads the dSYM a debug build leaves
   beside the program (clang writes it when it compiles and links in one
   step). The main image's load address is handed over with -l, so the
   run-time addresses are asked as they are; each answer line ends in
   "(file:line)". */
static void sp_bt_lines_ask(void **buf, int n, int *lines, char **files) {
  char exe[1024];
  uint32_t el = sizeof exe;
  if (_NSGetExecutablePath(exe, &el) != 0 || strchr(exe, '\'')) return;
  const struct mach_header *mh = _dyld_get_image_header(0);
  if (!mh) return;
  char cmd[4096];
  int o = snprintf(cmd, sizeof cmd, "atos -o '%s' -l 0x%lx", exe, (unsigned long)(uintptr_t)mh);
  for (int i = 0; i < n && o < (int)sizeof cmd - 32; i++)
    o += snprintf(cmd + o, sizeof cmd - (size_t)o, " 0x%lx", (unsigned long)((uintptr_t)buf[i] - 1));
  if (o < (int)sizeof cmd - 16) snprintf(cmd + o, sizeof cmd - (size_t)o, " 2>/dev/null");
  FILE *p = popen(cmd, "r");
  if (!p) return;
  char line[2048];
  for (int i = 0; i < n && SP_SIG_BLOCKING(fgets(line, sizeof line, p)); i++) {
    lines[i] = 0;   /* answered, if with no line (sp_bt_lines keeps it) */
    char *close = strrchr(line, ')');
    char *open = close ? strrchr(line, '(') : NULL;
    char *c = open ? strrchr(open, ':') : NULL;
    if (c && c < close && c[1] >= '1' && c[1] <= '9') {
      lines[i] = atoi(c + 1);
      if (files) files[i] = strndup(open + 1, (size_t)(c - open - 1));
    }
  }
  pclose(p);
}
#endif

#if (defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__)) && defined(HAVE_EXECINFO_H)
#ifdef SP_THREADS
#include <pthread.h>
/* only the threaded runtime runs Ruby on more than one OS thread; the other
   links no libpthread (a -static link with an older glibc would miss it) */
static pthread_mutex_t sp_bt_line_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_BT_LINE_LOCK()   sp_mutex_rt_lock(&sp_bt_line_lock)
#define SP_BT_LINE_UNLOCK() sp_mutex_rt_unlock(&sp_bt_line_lock)
#else
#define SP_BT_LINE_LOCK()   ((void)0)
#define SP_BT_LINE_UNLOCK() ((void)0)
#endif
/* The lines sp_bt_lines_ask found, by return address. Every rescue in a debug
   build formats the backtrace of its raise, and each ask starts addr2line (or
   atos), a few milliseconds a time: a program raising and rescuing in a loop
   ran about 2,000 times slower under --debug. The program's file does not
   change while it runs, so an address answered once is answered from here;
   only addresses not seen yet are asked. An answer without a line is kept
   too, but an address the tool gave no answer for (it failed to start) is
   not, so a later backtrace asks it again. The table stops growing when
   full; what does not fit is asked each time, as before. */
#define SP_BT_LINE_CACHE 4096   /* a power of two */
typedef struct { void *addr; int line; char *file; } sp_bt_line_ent;
static SP_BIG_BSS sp_bt_line_ent sp_bt_line_cache[SP_BT_LINE_CACHE];
static int sp_bt_line_cached = 0;

static sp_bt_line_ent *sp_bt_line_slot(void *addr) {   /* under the lock */
  size_t h = ((uintptr_t)addr >> 2) * (size_t)0x9E3779B97F4A7C15ULL;
  for (size_t k = 0; k < SP_BT_LINE_CACHE; k++) {
    sp_bt_line_ent *e = &sp_bt_line_cache[(h + k) & (SP_BT_LINE_CACHE - 1)];
    if (!e->addr || e->addr == addr) return e;
  }
  return NULL;
}

static void sp_bt_lines(void **buf, int n, int *lines, char **files) {
  void **miss = (void **)malloc(sizeof *miss * (size_t)n);
  int *mi = (int *)malloc(sizeof *mi * (size_t)n);
  int m = 0;
  if (!miss || !mi) { free(miss); free(mi); sp_bt_lines_ask(buf, n, lines, files); return; }
  SP_BT_LINE_LOCK();
  for (int i = 0; i < n; i++) {
    sp_bt_line_ent *e = sp_bt_line_slot(buf[i]);
    if (e && e->addr) {
      lines[i] = e->line;
      if (files && e->file) files[i] = strdup(e->file);
    } else { miss[m] = buf[i]; mi[m] = i; m++; }
  }
  SP_BT_LINE_UNLOCK();
  if (m > 0) {
    /* asked outside the lock: the tool runs for milliseconds. A frame the
       tool answered has a line, or the line 0 an answer without one leaves;
       ml < 0 marks one it never answered (a negative line never comes back) */
    int *ml = (int *)malloc(sizeof *ml * (size_t)m);
    char **mf = (char **)calloc((size_t)m, sizeof *mf);
    if (ml && mf) {
      for (int k = 0; k < m; k++) ml[k] = -1;
      sp_bt_lines_ask(miss, m, ml, mf);
      SP_BT_LINE_LOCK();
      for (int k = 0; k < m; k++) {
        if (ml[k] < 0) continue;
        lines[mi[k]] = ml[k];
        if (files && mf[k]) files[mi[k]] = strdup(mf[k]);
        sp_bt_line_ent *e = sp_bt_line_cached < SP_BT_LINE_CACHE * 3 / 4 ? sp_bt_line_slot(miss[k]) : NULL;
        if (e && !e->addr) {
          e->addr = miss[k]; e->line = ml[k]; e->file = mf[k]; mf[k] = NULL;
          sp_bt_line_cached++;
        }
      }
      SP_BT_LINE_UNLOCK();
      for (int k = 0; k < m; k++) free(mf[k]);
    }
    free(ml); free(mf);
  }
  free(miss); free(mi);
}
#else
static void sp_bt_lines(void **buf, int n, int *lines, char **files) { (void)buf; (void)n; (void)lines; (void)files; }
#endif

/* Do two spellings name one source file? addr2line answers the path the
   #line directive gave, atos only its base name: equal, or the longer ends
   in "/" + the shorter. */
static int sp_bt_same_file(const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b);
  if (la < lb) { const char *t = a; a = b; b = t; size_t tl = la; la = lb; lb = tl; }
  if (strcmp(a + (la - lb), b) != 0) return 0;
  return la == lb || a[la - lb - 1] == '/';
}

/* How many blocks deep the frame of C symbol sym is at file:line, from the
   table codegen emits (bt_block_table); 0 for a line not in it. */
static int sp_bt_block_depth(const char *sym, const char *file, int line) {
  if (!file || line <= 0) return 0;
  for (int i = 0; i < sp_bt_nblocks; i++) {
    const sp_bt_block *b = &sp_bt_blocks[i];
    if (b->line == line && strcmp(b->sym, sym) == 0 && sp_bt_same_file(b->file, file)) return b->depth;
  }
  return 0;
}

/* Is file, where sp_bt_lines found a frame's line, C source: the runtime's
   (a Kernel method it implements, spinel_rt.h's sp_Kernel_require) rather
   than the program's, whose lines are its .rb files' (#line)? */
static int sp_bt_c_source(const char *file) {
  size_t l = file ? strlen(file) : 0;
  return l > 2 && file[l - 2] == '.' && (file[l - 1] == 'c' || file[l - 1] == 'h');
}

#ifdef __OpenBSD__
#include <dlfcn.h>
#include <link.h>
/* OpenBSD's dladdr answers the nearest exported symbol below an address
   whatever the symbol's size, so a static function's frame took the name of
   the function before it in the program. glibc's checks the size: a frame
   of the program here is named only when it lies within its symbol. */
static int sp_bt_within_symbol(void *addr) {
  Dl_info di, self;
  if (!dladdr(addr, &di) || !di.dli_saddr) return 0;
  if (!dladdr((void *)sp_bt_within_symbol, &self) || di.dli_fbase != self.dli_fbase) return 1;
  uintptr_t base = (uintptr_t)di.dli_fbase, bias = sp_bt_load_bias(di.dli_fbase);
  const Elf_Sym *sym = NULL;
  const Elf_Word *hash = NULL;
  for (const Elf_Dyn *d = _DYNAMIC; d->d_tag != DT_NULL; d++) {
    uintptr_t v = (uintptr_t)d->d_un.d_ptr;
    if (v < base) v += base;
    if (d->d_tag == DT_SYMTAB) sym = (const Elf_Sym *)v;
    else if (d->d_tag == DT_HASH) hash = (const Elf_Word *)v;
  }
  if (!sym || !hash) return 1;
  for (Elf_Word k = 0; k < hash[1]; k++)
    if (bias + sym[k].st_value == (uintptr_t)di.dli_saddr && sym[k].st_size)
      return (uintptr_t)addr < (uintptr_t)di.dli_saddr + sym[k].st_size;
  return 1;
}
#endif

sp_StrArray *sp_bt_format(void **buf, int n) {
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  if (!sp_bt_enabled || n <= 0) return a;
  /* Each frame is named at its return address less one, the call itself, as
     sp_bt_lines asks its line: a method whose last statement raises calls a
     function that does not return, and gcc ends the method on that call, so
     its return address is the first byte past the method and named no
     method (the raising method's frame was dropped). */
  void **at = (void **)malloc(sizeof *at * (size_t)n);
  if (!at) return a;
  for (int i = 0; i < n; i++) at[i] = i > 0 ? (void *)((char *)buf[i] - 1) : buf[i];
  char **syms = backtrace_symbols(at, n);
#ifdef __OpenBSD__
  for (int i = 0; syms && i < n; i++)
    if (!sp_bt_within_symbol(at[i])) syms[i] = (char *)"0x0 <???>";
#endif
  free(at);
  if (!syms) return a;
  const char *src = (sp_bt_srcfile && sp_bt_srcfile[0]) ? sp_bt_srcfile : "(spinel)";
  int *lines = (int *)calloc((size_t)n, sizeof *lines);
  char **lfiles = (char **)calloc((size_t)n, sizeof *lfiles);
  char **names = (char **)calloc((size_t)n, sizeof *names);
  const char **files = (const char **)calloc((size_t)n, sizeof *files);
  if (!names || !files) { free(names); free(files); free(lfiles); free(lines); free(syms); return a; }
  if (lines) sp_bt_lines(buf, n, lines, lfiles);
  char prev[256]; prev[0] = 0;
  int prev_cold = 0;
  for (int i = 0; i < n; i++) {
    char raw[256]; raw[0] = 0;
    int cold = 0;
    char *name = (char *)sp_bt_symbol(syms[i], raw, sizeof raw, &cold);  /* always strdup'd; free after use */
    /* the method's own frame under the outlined cold piece it called names
       the same Ruby frame again: the piece's frame stands for it, at the
       raising line (a bare gcc `.cold` is not flagged, see sp_bt_symbol) */
    int again = name && prev_cold && !cold && strcmp(raw, prev) == 0;
    snprintf(prev, sizeof prev, "%s", raw);
    prev_cold = name ? cold : 0;
    if (again) { free(name); continue; }
    if (!name) continue;
    /* a method of a required file names that file, not the entry script */
    const char *file = src;
    if (sp_bt_files)
      for (const char *const *f = sp_bt_files; f[0]; f += 2)
        if (strcmp(f[0], raw) == 0) { file = f[1]; break; }
    /* a line inside a block run in the method's own function: CRuby's
       `block in X`, `block (2 levels) in X` */
    int depth = (lines && lfiles) ? sp_bt_block_depth(raw, lfiles[i], lines[i]) : 0;
    if (depth > 0) {
      char bn[320];
      if (depth == 1) snprintf(bn, sizeof bn, "block in %s", name);
      else snprintf(bn, sizeof bn, "block (%d levels) in %s", depth, name);
      free(name);
      name = strdup(bn);
    }
    names[i] = name;
    files[i] = file;
  }
  /* A frame in the runtime's C is at the place it was called from, as
     CRuby's C methods are: `main.rb:2:in 'Kernel#require'` above
     `main.rb:2:in '<main>'`. Outermost first, so a run of them takes the
     Ruby frame below it. */
  for (int i = n - 1, outer = -1; i >= 0; i--) {
    if (!names[i]) continue;
    if (lines && lfiles && sp_bt_c_source(lfiles[i]) && outer >= 0) { files[i] = files[outer]; lines[i] = lines[outer]; }
    outer = i;
  }
  for (int i = 0; i < n; i++) {
    if (!names[i]) continue;
    if (lines && lines[i] > 0) sp_StrArray_push_e(a, sp_String_new_shared(sp_sprintf("%s:%d:in `%s'", files[i], lines[i], names[i])));
    else sp_StrArray_push_e(a, sp_String_new_shared(sp_sprintf("%s:in `%s'", files[i], names[i])));
    free(names[i]);
  }
  if (lfiles) for (int i = 0; i < n; i++) free(lfiles[i]);
  free(lfiles);
  free(lines);
  free(names);
  free(files);
  free(syms);
  return a;
}

#include <fcntl.h>
#include <sys/file.h>
#include "sp_sched.h"   /* sp_native_enter / sp_native_leave for a waiting flock */
#include <sys/wait.h>

/* ---- File / Dir surface ops moved from spinel_rt.h ----
   Path-level libc wrappers (stat family, Dir handle ops, FileTest
   helpers): cold, and every dependency is lib-visible. Prototypes
   first: the bodies keep their original header order, but a few
   helpers were forward-referenced there. */
const char *sp_File_gets_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp);
sp_StrArray *sp_File_readlines_sep(sp_File *f, const char *sep, sp_bool chomp);
sp_StrArray *sp_file_readlines_sep(const char *path, const char *sep, sp_bool chomp);
const char *sp_File_readline_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp);
/* gets/readline distinguish an explicit zero from an omitted or nil limit. */
const char *sp_File_gets_limit(sp_File *f, const char *sep, sp_oint limit, sp_bool chomp) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sep);
  if (!limit.nil && limit.v == 0) {
    SP_IO_OPEN(f);
    char *r = sp_str_alloc(0);
    r[0] = 0;
    if (f->bin_flag) sp_str_mark_binary(r);
    return r;
  }
  return sp_File_gets_sep(f, sep, limit.nil ? 0 : limit.v, chomp);
}
const char *sp_File_readline_limit(sp_File *f, const char *sep, sp_oint limit, sp_bool chomp) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sep);
  const char *r = sp_File_gets_limit(f, sep, limit, chomp);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}

const char *sp_File_getc(sp_File *f);
const char *sp_File_readchar(sp_File *f);
sp_oint sp_File_getbyte(sp_File *f);
sp_RbVal sp_File_ungetc(sp_File *f, sp_RbVal v);
const char *sp_File_readpartial(sp_File *f, sp_int n);
sp_int sp_File_sysseek(sp_File *f, sp_int off, sp_int whence);
sp_RbVal sp_File_flock(sp_File *f, sp_int op);
sp_int sp_File_fsync(sp_File *f);
sp_RbVal sp_File_putc(sp_File *f, sp_RbVal v);
sp_int sp_poly_arg_int(sp_RbVal v);
SP_NORETURN void sp_raise_nil_to_int(int of_wording);
const char *sp_file_ftype(const char *path);
sp_bool sp_file_readable(const char *path);
sp_bool sp_file_writable(const char *path);
sp_bool sp_file_executable(const char *path);
sp_bool sp_file_readable_real(const char *path);
sp_bool sp_file_writable_real(const char *path);
sp_bool sp_file_executable_real(const char *path);
const char *sp_file_realdirpath(const char *path);
sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
const char *sp_addrinfo_inspect(sp_Addrinfo *a);
const char *sp_addrinfo_inspect_sockaddr(sp_Addrinfo *a);
sp_Addrinfo *sp_addrinfo_empty(sp_int stype);
sp_SockOpt *sp_sockopt_new(sp_int family, sp_int level, sp_int optname, const char *data);
sp_File *sp_io_for_fd(sp_int fd, const char *mode, sp_bool autoclose);
sp_File *sp_io_wait_events(sp_File *f, double timeout, sp_int kind);
sp_RbVal sp_io_select(sp_PolyArray *rd, sp_PolyArray *wr, sp_PolyArray *er, double timeout);
sp_oint sp_file_size_q(const char *path);
sp_bool sp_file_pipe(const char *path);
sp_bool sp_file_identical(const char *a, const char *b);
const char *sp_file_realpath(const char *path);
const char *sp_file_read_len(const char *path, sp_int n);
const char *sp_file_read_at(const char *path, sp_int n, sp_int off);
const char *sp_file_read_from(const char *path, sp_int off);
const char *sp_file_read_o(const char *path, sp_oint n);
const char *sp_file_read_at_o(const char *path, sp_oint n, sp_int off);
void sp_file_read_open_check(const char *path);
void sp_file_read_offset_check(const char *path, sp_int off, int bin);
sp_int sp_file_chmod(sp_int mode, const char *path);
sp_int sp_file_truncate(const char *path, sp_int n);
sp_int sp_file_write_at(const char *path, const char *data, sp_int off);
sp_int sp_file_write_mode(const char *path, const char *data, const char *mode);
sp_int sp_file_write_perm(const char *path, const char *data, const char *mode, sp_oint perm);
sp_File *sp_File_open_flags(const char *path, sp_int fl);
sp_File *sp_File_open_flags_perm(const char *path, sp_int fl, sp_oint perm);
void sp_file_stat_scan(void *p);
sp_File *sp_file_stat_handle(const char *path);
sp_int sp_file_stat_mode(const char *path);
sp_bool sp_file_fnmatch(const char *pat, const char *path, sp_int flags);
sp_StrArray *sp_file_split(const char *path);
sp_bool sp_file_zero(const char *path);
const char *sp_file_dirname(const char *path);
const char *sp_dir_pwd(void);
sp_int sp_dir_mkdir(const char *path);
sp_int sp_dir_mkdir_mode(const char *path, sp_int mode);
sp_int sp_dir_rmdir(const char *path);
sp_int sp_dir_chdir(const char *path);
const char *sp_dir_home(void);
void sp_Dir_fin(void *p);
void sp_Dir_scan(void *p);
sp_Dir *sp_Dir_new(const char *path);
sp_Dir *sp_Dir_for_fd(sp_int fd);
sp_StrArray *sp_Dir_entries_h(sp_Dir *d, sp_int children);
sp_int sp_Dir_fchdir(sp_int fd);
const char *sp_Dir_read(sp_Dir *d);
const char *sp_Dir_path(sp_Dir *d);
sp_RbVal sp_Dir_close(sp_Dir *d);
sp_Dir *sp_Dir_rewind(sp_Dir *d);
sp_int sp_Dir_tell(sp_Dir *d);
sp_Dir *sp_Dir_seek(sp_Dir *d, sp_int pos);
sp_int sp_Dir_fileno(sp_Dir *d);
sp_StrArray *sp_dir_entries(const char *path);
sp_bool sp_dir_empty(const char *path);
const char *sp_dir_home_user(const char *user);
sp_StrArray *sp_dir_children(const char *path);

/* Does the UTF-8 text s[0..len) end inside a valid character, one that more
   bytes could complete? A lead byte that can start no character (C0, C1, F5
   and up), or a second byte out of the range its lead allows, is invalid at
   once and is not waited for. */
static int sp_File_tail_incomplete(const unsigned char *s, size_t len) {
  size_t i = len;
  int back = 0;
  while (i > 0 && back < 3 && (s[i - 1] & 0xC0) == 0x80) { i--; back++; }
  if (i == 0) return 0;
  unsigned char lead = s[i - 1];
  if (lead < 0xC2 || lead > 0xF4) return 0;
  if (back >= 1) {
    unsigned char lo = 0x80, hi = 0xBF, c1 = s[i];
    if (lead == 0xE0) lo = 0xA0;
    else if (lead == 0xED) hi = 0x9F;
    else if (lead == 0xF0) lo = 0x90;
    else if (lead == 0xF4) hi = 0x8F;
    if (c1 < lo || c1 > hi) return 0;
  }
  int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
  return need > back + 1;
}

/* Worker-local reusable scratch buffer for synchronous stdio getdelim reads
   in sp_File_gets_sep. Ownership stays in the TLS slot across sp_io_getdelim
   (non-own_buf streams never park or run Ruby callbacks during getdelim), so
   a signal unwinding via longjmp (SP_SIG_BLOCKING) cannot leak it; it is then
   detached into stack locals before sp_str_alloc (which may trigger GC and
   synchronous finalizers in SP_THREADS) and returned if cap <= 65536. */
static SP_TLS char *sp_gets_tls_buf = NULL;
static SP_TLS size_t sp_gets_tls_cap = 0;

static inline void sp_gets_tls_trim(void) {
  if (sp_gets_tls_cap > 65536) {
    free(sp_gets_tls_buf);
    sp_gets_tls_buf = NULL;
    sp_gets_tls_cap = 0;
  }
}

static inline void sp_gets_tls_return(char *buf, size_t bcap) {
  if (bcap <= 65536 && !sp_gets_tls_buf) {
    sp_gets_tls_buf = buf;
    sp_gets_tls_cap = bcap;
  } else {
    free(buf);
  }
}

const char *sp_File_gets_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sep);
  SP_IO_OPEN(f);
  sp_io_check_readable(f);
  if (!sp_io_wait_readable(f)) return NULL;
  SP_IO_OPEN(f);   /* the park can return after another thread closed the handle */
  /* an empty separator is paragraph mode, a nil one (NULL) reads to the end;
     a separator that starts with a NUL byte is not empty (strlen cannot tell) */
  int para = sep && sep[0] == '\0' && sp_str_byte_len(sep) == 0;
  if (para) sep = SPL("\n\n");
  size_t sl = para ? 2 : sp_str_byte_len(sep);
  int bin = sp_File_reads_binary(f);
  /* fast path 1: any single-byte separator that cannot collide with a UTF-8
     continuation byte, with no limit, reads via getdelim (or directly from
     own_buf) instead of fgetc per byte. getdelim answers the line whole,
     however long, with its byte count, so a NUL inside it neither ends the
     line nor drops what follows. */
  if (sl == 1 && limit <= 0 && (bin || ((unsigned char)sep[0] & 0xC0) != 0x80)) {
    int delim = (unsigned char)sep[0];
    char *r;
    if (f->own_buf) {
      r = sp_io_rbuf_getdelim_str(f, delim, chomp);
      if (!r) return NULL;
    } else {
      sp_gets_tls_trim();
      ssize_t got = sp_io_getdelim(f, &sp_gets_tls_buf, &sp_gets_tls_cap, delim);
      if (got < 0) {
        sp_gets_tls_trim();
        return NULL;
      }
      char *buf = sp_gets_tls_buf;
      size_t bcap = sp_gets_tls_cap;
      sp_gets_tls_buf = NULL;
      sp_gets_tls_cap = 0;
      size_t n = (size_t)got;
      /* chomp strips the delimiter, and for "\n" strips a preceding "\r" too */
      if (chomp && n && (unsigned char)buf[n - 1] == (unsigned char)delim) {
        n--;
        if (delim == '\n' && n && buf[n - 1] == '\r') n--;
      }
      r = sp_str_alloc(n);
      if (n) memcpy(r, buf, n);
      sp_gets_tls_return(buf, bcap);
    }
    if (bin) sp_str_mark_binary(r);   /* a socket's line is BINARY */
    sp_last_lineno = ++f->lineno;
    return r;
  }
  /* fast path 2: gets(nil) with no limit reads remaining stream in bulk. */
  if (!sep && limit <= 0) {
    int e = 0;
    const char *r;
    if (f->own_buf || f->park == 2) {
      r = sp_slurp_stream_parked(f);
    } else {
      r = sp_slurp_file_err(f, 1, &e);
      if (e) sp_io_raise_read_error(f, e, 1);
    }
    if (!r || sp_str_byte_len(r) == 0) return NULL;
    if (bin) sp_str_mark_binary((char *)r);
    sp_last_lineno = ++f->lineno;
    return r;
  }
  /* fast path 3: multi-byte separator (e.g. "\r\n", paragraph mode "" -> "\n\n",
     custom delimiters) with no limit scans via memchr on own_buf or loops
     sp_io_getdelim on the separator's last byte for stdio. */
  if (sl > 1 && limit <= 0) {
    if (para) {
      int ch;
      while ((ch = sp_io_getc(f)) == '\n') { }
      if (ch == EOF) return NULL;
      sp_io_ungetc(f, ch);
    }
    char *r = NULL;
    SP_GC_ROOT_STR(r);
    int ended = 0;
    if (f->own_buf) {
      r = sp_io_rbuf_getsep_str(f, sep, sl, bin, chomp, &ended);
    } else {
      unsigned char last = (unsigned char)sep[sl - 1];
      sp_gets_tls_trim();
      ssize_t got = sp_io_getdelim(f, &sp_gets_tls_buf, &sp_gets_tls_cap, last);
      if (got < 0) {
        sp_gets_tls_trim();
        return NULL;
      }
      char *buf = sp_gets_tls_buf;
      size_t bcap = sp_gets_tls_cap;
      sp_gets_tls_buf = NULL;
      sp_gets_tls_cap = 0;
      size_t n = (size_t)got;
      if (n > SP_COLD_STR_MAX_LEN) {
        sp_gets_tls_return(buf, bcap);
        sp_raise_cls("NoMemoryError", "failed to allocate memory");
      }
      int matched = n >= sl && (unsigned char)buf[n - 1] == last &&
                    (bin || !(((unsigned char)buf[n - sl] & 0xC0) == 0x80 && n > sl)) &&
                    memcmp(buf + n - sl, sep, sl) == 0;
      if (matched || n == 0 || (unsigned char)buf[n - 1] != last) {
        ended = matched;
        if (chomp && ended) n -= sl;
        r = sp_str_alloc(n);
        if (n) memcpy(r, buf, n);
        sp_gets_tls_return(buf, bcap);
      } else {
        size_t acap = n < 256 ? 512 : (n <= SP_COLD_STR_MAX_LEN / 2 ? n * 2 : SP_COLD_STR_MAX_LEN);
        char *acc = sp_str_alloc(acap);
        SP_GC_ROOT_STR(acc);
        memcpy(acc, buf, n);
        sp_gets_tls_return(buf, bcap);
        size_t len = n;
        for (;;) {
          sp_gets_tls_trim();
          ssize_t g2 = sp_io_getdelim(f, &sp_gets_tls_buf, &sp_gets_tls_cap, last);
          if (g2 < 0) { sp_gets_tls_trim(); break; }
          char *b2 = sp_gets_tls_buf;
          size_t bc2 = sp_gets_tls_cap;
          sp_gets_tls_buf = NULL;
          sp_gets_tls_cap = 0;
          size_t m = (size_t)g2;
          if (m == 0) { sp_gets_tls_return(b2, bc2); break; }
          if (m > acap - len) {
            if (m > SP_COLD_STR_MAX_LEN - len) {
              sp_gets_tls_return(b2, bc2);
              sp_raise_cls("NoMemoryError", "failed to allocate memory");
            }
            size_t need = len + m;
            size_t nc = acap <= SP_COLD_STR_MAX_LEN / 2 ? acap * 2 : SP_COLD_STR_MAX_LEN;
            while (nc < need) nc = nc <= SP_COLD_STR_MAX_LEN / 2 ? nc * 2 : SP_COLD_STR_MAX_LEN;
            char *na = sp_str_alloc(nc);
            memcpy(na, acc, len);
            acc = na;
            acap = nc;
          }
          memcpy(acc + len, b2, m);
          len += m;
          sp_gets_tls_return(b2, bc2);
          if ((unsigned char)acc[len - 1] != last) break;
          if (len >= sl &&
              (bin || !(((unsigned char)acc[len - sl] & 0xC0) == 0x80 && len > sl)) &&
              memcmp(acc + len - sl, sep, sl) == 0) {
            ended = 1;
            break;
          }
        }
        if (chomp && ended) len -= sl;
        if (len >= acap / 2) {
          acc[len] = 0;
          sp_str_set_len(acc, len);
          r = acc;
        } else {
          r = sp_str_alloc(len);
          if (len) memcpy(r, acc, len);
        }
      }
    }
    if (para && ended) {
      int ch;
      while ((ch = sp_io_getc(f)) == '\n') { }
      if (ch != EOF) sp_io_ungetc(f, ch);
    }
    if (!r) return NULL;
    if (bin) sp_str_mark_binary(r);
    sp_last_lineno = ++f->lineno;
    return r;
  }
  /* Fiber-local stack buffer for short lines, spilling to GC-managed memory
     only when a line exceeds sizeof(sb) - 2: a read below can raise or park
     (sp_io_rbuf_fill), and a raise would not come back to free a malloc'd
     buffer, while a fiber-local stack buffer is safe across parks and avoids
     upfront GC allocations on short records and EOF. */
  char sb[256];
  char *gbuf = NULL;
  SP_GC_ROOT_STR(gbuf);
  char *buf = sb;
  size_t cap = sizeof(sb), len = 0;
  int ch;
  /* a paragraph does not start with blank lines */
  if (para) {
    while ((ch = sp_io_getc(f)) == '\n') { }
    if (ch == EOF) return NULL;
    sp_io_ungetc(f, ch);
  }
  int ended = 0, extra = 16;
  sp_int lim = limit;
  if (f->own_buf) {
    for (;;) {
      size_t rem = lim > 0 ? (size_t)(lim - (sp_int)len) : (cap - len);
      if (len + 2 > cap || (rem > cap - len && cap < 4096)) {
        size_t want_room = rem < 4096 ? rem : 4096;
        if (want_room + 2 > SP_COLD_STR_MAX_LEN - len)
          sp_raise_cls("NoMemoryError", "failed to allocate memory");
        size_t need = len + want_room + 2;
        size_t nc = cap <= SP_COLD_STR_MAX_LEN / 2 ? cap * 2 : SP_COLD_STR_MAX_LEN;
        while (nc < need) nc = nc <= SP_COLD_STR_MAX_LEN / 2 ? nc * 2 : SP_COLD_STR_MAX_LEN;
        char *nb = sp_str_alloc(nc);
        if (len) memcpy(nb, buf, len);
        gbuf = nb;
        buf = nb;
        cap = nc;
      }
      size_t room = cap - len;
      size_t max_take = (lim > 0 && (size_t)(lim - (sp_int)len) < room) ? (size_t)(lim - (sp_int)len) : room;
      size_t got = sp_io_rbuf_take_until(f, buf, len, max_take, sep, sl, bin, &ended);
      if (got == 0) {
        if (!sp_io_rbuf_fill(f)) break;
        continue;
      }
      len += got;
      if (ended) break;
      if (lim > 0 && (sp_int)len == lim) {
        if (extra > 0 && !bin && sp_File_tail_incomplete((const unsigned char *)buf, len)) {
          lim = (sp_int)len + 1;
          extra--;
          continue;
        }
        break;
      }
    }
  } else {
    /* one use for the line: each use costs two atomic steps */
    FILE *fp = sp_io_enter(f);
    int e = 0;
    sp_io_ahead_fill(f);
    size_t buffered = sp_io_ahead_split(f);
    for (;;) {
      sp_io_clear_stale(fp);
      ch = SP_SIG_BLOCKING(fgetc(fp));
      if (ch == EOF) { e = sp_io_read_errno(f); break; }
      if (len + 2 > cap) {
        if (cap >= SP_COLD_STR_MAX_LEN) {
          sp_io_leave(f);
          sp_raise_cls("NoMemoryError", "failed to allocate memory");
        }
        size_t nc = cap <= SP_COLD_STR_MAX_LEN / 2 ? cap * 2 : SP_COLD_STR_MAX_LEN;
        char *nb = sp_str_alloc(nc);
        memcpy(nb, buf, len);
        gbuf = nb;
        buf = nb;
        cap = nc;
      }
      buf[len++] = (char)ch;
      /* the separator ends the line where it is matched whole, and not where
         it would start inside a character (on a continuation byte) */
      if (sl && (unsigned char)ch == (unsigned char)sep[sl - 1] && len >= sl &&
          (bin || !(((unsigned char)buf[len - sl] & 0xC0) == 0x80 && len > sl)) &&
          memcmp(buf + len - sl, sep, sl) == 0) { ended = 1; break; }
      /* the limit cuts the line wherever it falls (CRuby 4.0.9; 4.0.7's
         getline let a byte that could end a longer separator pass it
         unchecked, and read on to the end) */
      if (lim > 0 && (sp_int)len == lim) {
        /* as CRuby's getline: a limit that falls inside a character reads on to
           its end (by up to 16 bytes) */
        if (extra > 0 && !bin && sp_File_tail_incomplete((const unsigned char *)buf, len)) { lim = (sp_int)len + 1; extra--; continue; }
        break;
      }
    }
    sp_io_ahead_line(f, buffered, len);
    sp_io_leave(f);
    if (e) sp_io_raise_read_error(f, e, 1);
  }
  /* and the blank lines after one are not part of the next */
  if (para && ended) {
    while ((ch = sp_io_getc(f)) == '\n') { }
    if (ch != EOF) sp_io_ungetc(f, ch);
  }
  if (len == 0) return NULL;
  if (chomp && ended && sl && len >= sl && memcmp(buf + len - sl, sep, sl) == 0) {
    len -= sl;
    if (sl == 1 && sep[0] == '\n' && len && buf[len - 1] == '\r') len--;
  }
  char *r = sp_str_alloc(len);
  if (len) memcpy(r, buf, len);
  if (bin) sp_str_mark_binary(r);
  sp_last_lineno = ++f->lineno;
  return r;
}
sp_StrArray *sp_File_readlines_sep(sp_File *f, const char *sep, sp_bool chomp) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sep);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  const char *l;
  while ((l = sp_File_gets_sep(f, sep, 0, chomp)) != NULL) sp_StrArray_push_e(a, sp_String_new_shared(l));
  return a;
}
sp_StrArray *sp_file_readlines_sep(const char *path, const char *sep, sp_bool chomp) {SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(sep); sp_file_path_nil(path);
  sp_File *f = sp_File_open(path, "r");
  SP_GC_ROOT(f);
  sp_StrArray *a = sp_File_readlines_sep(f, sep, chomp);
  sp_File_close(f);
  return a;
}
const char *sp_File_readline_sep(sp_File *f, const char *sep, sp_int limit, sp_bool chomp) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sep);
  const char *r = sp_File_gets_sep(f, sep, limit, chomp);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}
const char *sp_File_getc(sp_File *f) {SP_GC_ROOT(f);
  sp_io_check_readable(f);
  if (!sp_io_wait_readable(f)) return NULL;
  int ch = sp_io_getc(f);
  if (ch == EOF) return NULL;
  /* A binary handle (a socket, a File opened "rb", one put in binmode or
     given ASCII-8BIT by set_encoding) has one-byte characters: reading on after a byte that looks like a UTF-8
     lead took the next bytes with it, and on a socket waited for bytes the
     peer had not sent (#7312). */
  int bin = sp_File_reads_binary(f);
  int extra = bin ? 0 : ((ch & 0xE0) == 0xC0) ? 1 : ((ch & 0xF0) == 0xE0) ? 2 : ((ch & 0xF8) == 0xF0) ? 3 : 0;
  char *r = sp_str_alloc((size_t)(1 + extra));
  SP_GC_ROOT_STR(r);   /* the next bytes' read can park (own_buf) */
  size_t n = 0;
  r[n++] = (char)ch;
  for (int i = 0; i < extra; i++) {
    int c2 = sp_io_getc(f);
    if (c2 == EOF) break;
    r[n++] = (char)c2;
  }
  r[n] = 0;
  sp_str_set_len(r, n);
  if (bin) sp_str_mark_binary(r);
  return r;
}
const char *sp_File_readchar(sp_File *f) {SP_GC_ROOT(f);
  const char *r = sp_File_getc(f);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}
sp_oint sp_File_getbyte(sp_File *f) {
  sp_io_check_readable(f);
  if (!sp_io_wait_readable(f)) return sp_oint_nil();
  int ch = sp_io_getc(f);
  return ch == EOF ? sp_oint_nil() : sp_oint_of((sp_int)ch);
}
sp_RbVal sp_File_ungetc(sp_File *f, sp_RbVal v) {
  sp_io_check_readable(f);
  const char *bytes = sp_rbval_string_bytes(v);
  if (bytes && bytes[0]) {
    size_t n = sp_str_byte_len(bytes);
    for (size_t i = n; i > 0; i--) sp_io_ungetc(f, (unsigned char)bytes[i - 1]);
  }
  /* an Integer is a codepoint of the encoding a read answers, as CRuby's
     rb_enc_uint_chr makes it: UTF-8's bytes, a byte of ASCII-8BIT */
  else if (v.tag == SP_TAG_INT) {
    sp_int i = v.v.i;
    if ((long long)i > (long long)UINT32_MAX)
      sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'unsigned int'", (long long)i));
    if (i < INT32_MIN)
      sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'unsigned int'", (long long)i));
    uint32_t cp = (uint32_t)i;
    int bin = sp_File_reads_binary(f), ascii = !bin && f->ext_enc == 3;
    const char *enc = bin ? "ASCII-8BIT" : ascii ? "US-ASCII" : "UTF-8";
    if ((bin && cp > 0xff) || (ascii && cp > 0x7f) || (cp >= 0xD800 && cp <= 0xDFFF) || cp >= 0xFFFFFFFEu)
      sp_raise_cls("RangeError", sp_sprintf("invalid codepoint 0x%X in %s", (unsigned)cp, enc));
    if (cp > 0x10FFFF) sp_raise_cls("RangeError", sp_sprintf("%u out of char range", (unsigned)cp));
    char u[4];
    int n = bin || ascii ? (u[0] = (char)cp, 1) : sp_utf8_encode(cp, u);
    for (int k = n; k > 0; k--) sp_io_ungetc(f, (unsigned char)u[k - 1]);
  }
  return sp_box_nil();
}
sp_int sp_File_sysseek(sp_File *f, sp_int off, sp_int whence) {
  SP_GC_ROOT(f);
  SP_IO_OPEN(f);
  if (sp_io_buffered(f)) sp_raise_cls("IOError", "sysseek for buffered IO");
  int w = (whence == 0) ? SEEK_SET : (whence == 1) ? SEEK_CUR : (whence == 2) ? SEEK_END : -1;
#if defined(SEEK_DATA) && defined(SEEK_HOLE)
  if (whence == SEEK_DATA || whence == SEEK_HOLE) {
    sp_io_write_settle(f);
    int fd = sp_io_fd_use(f);
    off_t at = lseek(fd, (off_t)off, (int)whence);
    sp_io_fd_unuse(f);
    if (at < 0) sp_io_raise_path_errno(f, "rb_io_sysseek");
    off = (sp_int)at;
    w = SEEK_SET;
  }
#endif
  if (w == -1) { errno = EINVAL; sp_io_raise_path_errno(f, "rb_io_sysseek"); }
  if (sp_io_seek(f, (off_t)off, w) != 0) sp_io_raise_path_errno(f, "rb_io_sysseek");
  return sp_File_tell(f);   /* (with a use of the stream) */
}
/* A blocking flock may be waiting on another thread of this program,
   and that thread may need a GC before it can unlock. So we leave the
   world while we wait, like a `blocking: true` FFI call, and the GC
   doesn't wait for us. EINTR retries instead of failing. */
void sp_sig_after_wait(void);
int sp_sig_trap_set(void);
extern volatile int sp_sig_pending_flag;
static int sp_sig_blocking_run(sp_File *file, int (*try_call)(int fd, void *ctx),
                               void (*on_exc)(void *ctx), void *ctx);

static int sp_sig_wait_pending(void) {
  return SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_ACQUIRE) &&
         !SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST);
}

/* Short interruptible sleep for single-threaded lock and FIFO waits.
   POSIX nanosleep(2) returns EINTR on signal delivery under SA_RESTART,
   and SP_SIG_BLOCKING raises default SIGINT / SIGTERM immediately. */
static int sp_sig_wait_slice(int us) {
  struct timespec req;
  req.tv_sec = us / 1000000;
  req.tv_nsec = (long)(us % 1000000) * 1000L;
  return SP_SIG_BLOCKING(nanosleep(&req, NULL));
}

sp_RbVal sp_File_flock(sp_File *f, sp_int op) {
  SP_GC_ROOT(f);
  SP_IO_OPEN(f);
  SP_STACK_ASK(2048);
  sp_io_flush_writable(f);   /* (what another process reads once it has the lock) */
  int r;
  if ((op & LOCK_NB) || !(op & (LOCK_SH | LOCK_EX))) {
    int fd = sp_io_fd_use(f);
    r = flock(fd, (int)op);
    sp_io_fd_unuse(f);
  }
  else {
    int mt = sp_sched_other_threads_live();
    if (!mt) {
      /* One thread: poll LOCK_NB between bounded interruptible sleeps so
         Signal.trap procs run on the normal stack, default SIGINT / SIGTERM
         raises while f has zero uses, and closing f in a trap raises IOError
         on the next check. */
      int us = 1000;
      for (;;) {
        sp_sig_after_wait();
        if (sp_sched_other_threads_live()) { mt = 1; break; }
        int fd = sp_io_fd_use(f);
        r = flock(fd, (int)op | LOCK_NB);
        sp_io_fd_unuse(f);
        if (r == 0 || (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR)) break;
        if (errno == EINTR) { us = 1000; continue; }
        if (sp_sig_wait_pending()) continue;
        if (sp_sig_wait_slice(us) < 0 && errno == EINTR) us = 1000;
        else if (us < 10000) us = us * 2 > 10000 ? 10000 : us * 2;
      }
    }
    if (mt) {
      int fd = sp_io_fd_use(f);
      sp_native_enter();
      while ((r = flock(fd, (int)op)) != 0 && errno == EINTR) {}
      int e = errno;   /* sp_native_leave may run GC work that changes it */
      sp_native_leave();
      sp_io_fd_unuse(f);
      errno = e;
    }
  }
  if (r == 0) return sp_box_int(0);
  /* a LOCK_NB request on a held lock answers false, as CRuby's does */
  if ((op & LOCK_NB) && (errno == EWOULDBLOCK || errno == EAGAIN)) return sp_box_bool(0);
  sp_file_raise_errno("rb_file_flock", f->path);
}
/* The length CRuby takes for a command: what fcntl(2) reads or writes there, 256 for one it does not know */
size_t sp_io_fcntl_len(sp_int cmd) {
  switch (cmd) {
#ifdef F_GETFD
  case F_GETFD: case F_GETFL: return 1;
  case F_DUPFD: case F_SETFD: case F_SETFL:
#if defined(__linux__)
    return sizeof(long);
#else
    return sizeof(int);
#endif
#endif
#ifdef F_GETOWN
  case F_GETOWN: return 1;
#endif
#if defined(F_GETLK) && !defined(_WIN32)
  case F_GETLK: case F_SETLK: case F_SETLKW: return sizeof(struct flock);
#endif
  default: return 256;
  }
}
typedef struct {
  sp_File *file;
  sp_int cmd;
  char *buf;
  int r;
  int err;
} sp_fcntl_call_ctx;

static int sp_fcntl_try_call(int fd, void *p) {
  sp_fcntl_call_ctx *c = (sp_fcntl_call_ctx *)p;
  if (SP_ATOMIC_LOAD(&c->file->closed, __ATOMIC_ACQUIRE)) return 1;
  int r = fcntl(fd, (int)c->cmd, c->buf);
  int e = errno;
  if (r == -1 && e == EINTR) return 1;
  c->r = r;
  c->err = e;
  return 0;
}

int sp_io_fcntl_buf(sp_File *f, sp_int cmd, char *buf) {
  SP_GC_ROOT(f);
  SP_IO_OPEN(f);
#if defined(F_GETFD) && !defined(_WIN32)
  /* (the flags are a number, the address here as in CRuby: what the handle knows of O_NONBLOCK follows them) */
  if (cmd == F_SETFL) return (int)sp_File_fcntl(f, cmd, (sp_int)(intptr_t)buf);
  SP_STACK_ASK(2048);
  /* F_SETLKW waits. With one thread, run the real kernel fcntl(2) under
     sp_sig_blocking_run so kernel EDEADLK detection is preserved while
     Signal.trap procs run on the normal guarded stack, default SIGINT /
     SIGTERM raises cleanly, and closing f in a trap raises IOError. With
     others a GC goes on without this thread. Each command goes this way:
     a 32-bit Linux kernel also waits for the old number 7, where F_SETLKW
     is 14 here (64-bit offsets), and macOS for F_SETLKWTIMEOUT. */
  if (!sp_sched_other_threads_live()) {
    sp_fcntl_call_ctx c = { f, cmd, buf, -1, 0 };
    if (!sp_sig_blocking_run(f, sp_fcntl_try_call, NULL, &c)) {
      if (c.r != -1) SP_IO_OPEN(f);
      errno = c.err;
      return c.r;
    }
    /* A trap proc spawned another thread: fall through to the mt path. */
  }
  int fd = sp_io_fd_use(f);
  sp_native_enter();
  int r;
  while ((r = fcntl(fd, (int)cmd, buf)) == -1 && errno == EINTR &&
         !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_ACQUIRE)) {}
  int e = errno;
  sp_native_leave();
  sp_io_fd_unuse(f);
  if (r == -1 && e == EINTR) SP_IO_OPEN(f);
  errno = e;
  return r;
#else
  (void)cmd; (void)buf;
  errno = EINVAL;
  return -1;
#endif
}
/* The length CRuby takes for a request: the one that the request encodes. The old requests of Linux (TIOCGWINSZ is
   0x5413) encode none, and a driver may write more than it says, so 256 is the least there. */
size_t sp_io_ioctl_len(sp_int req) {
#if defined(IOCPARM_LEN)
  return IOCPARM_LEN((unsigned long)req);
#elif defined(_IOC_SIZE)
  size_t n = ((unsigned long)req & 0xffff0000UL) ? _IOC_SIZE((unsigned int)req) : 0;
  return n < 256 ? 256 : n;
#else
  (void)req;
  return 256;
#endif
}
/* the request as the kernel compares it: Linux takes its low 32 bits */
#if defined(__linux__)
typedef unsigned int sp_ioctl_req;
#else
typedef unsigned long sp_ioctl_req;
#endif
/* IO#ioctl's call; -1 with errno for a failed one */
int sp_io_ioctl(sp_File *f, sp_int req, sp_int n, char *buf) {
  SP_GC_ROOT(f);
  SP_IO_OPEN(f);
#if defined(FIONBIO) && defined(F_GETFL) && !defined(_WIN32) && !defined(__wasi__)
  /* FIONBIO sets the flag that F_SETFL sets, with what the handles keep about it */
  if (buf && (sp_ioctl_req)req == (sp_ioctl_req)FIONBIO) {
    int on;
    memcpy(&on, buf, sizeof on);
    sp_io_set_nonblock(f, on);
    return 0;
  }
#endif
#if defined(_WIN32)
  /* lib/win32's ioctl reads or writes at the argument of these, where a kernel checks the address */
  if (!buf && ((sp_ioctl_req)req == (sp_ioctl_req)FIONREAD || (sp_ioctl_req)req == (sp_ioctl_req)FIONBIO ||
               (sp_ioctl_req)req == (sp_ioctl_req)TIOCGWINSZ)) {
    errno = EFAULT;
    return -1;
  }
#endif
  SP_STACK_ASK(2048);
  int fd = sp_io_fd_use(f);
  /* a request may wait (TIOCDRAIN), so a GC goes on without this thread, as in flock */
  int others = sp_sched_other_threads_live();
  if (others) sp_native_enter();
  int r = buf ? ioctl(fd, (unsigned long)req, buf) : ioctl(fd, (unsigned long)req, (long)n);
  int e = errno;
  if (others) sp_native_leave();
  sp_io_fd_unuse(f);
  errno = e;
  return r;
}
sp_int sp_File_fsync(sp_File *f) {
  SP_IO_OPEN(f);
  FILE *fp = sp_io_enter(f);
  fflush(fp);
  fsync(fileno(fp));
  sp_io_leave(f);
  return 0;
}
sp_RbVal sp_File_putc(sp_File *f, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (sp_rbval_is_string(v)) {
    /* an empty String writes nothing, on a closed handle too */
    const char *bytes = sp_rbval_string_bytes(v);
    size_t len = bytes ? sp_str_byte_len(bytes) : 0;
    if (len) { SP_IO_OPEN(f); sp_File_put_char(f, bytes, len); }
    return v;
  }
  /* anything else is converted as an Integer that a C int holds, before the
     stream is looked at, and its low byte is written */
  sp_int n = v.tag == SP_TAG_INT ? v.v.i : sp_poly_arg_int(v);
  if (n > INT_MAX || n < INT_MIN)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", (long long)n, n < 0 ? "small" : "big"));
  SP_IO_OPEN(f);
  sp_File_put_byte(f, (int)(n & 0xff));
  return v;
}
static const char *sp_mode_ftype(mode_t mode) {
  if (S_ISREG(mode)) return (&("\xff" "file")[1]);
  if (S_ISDIR(mode)) return (&("\xff" "directory")[1]);
  if (S_ISLNK(mode)) return (&("\xff" "link")[1]);
  if (S_ISFIFO(mode)) return (&("\xff" "fifo")[1]);
  if (S_ISCHR(mode)) return (&("\xff" "characterSpecial")[1]);
  if (S_ISBLK(mode)) return (&("\xff" "blockSpecial")[1]);
#ifdef S_ISSOCK
  if (S_ISSOCK(mode)) return (&("\xff" "socket")[1]);
#endif
  return (&("\xff" "unknown")[1]);
}
const char *sp_file_ftype(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  struct stat st;
  if (lstat(path ? path : "", &st) != 0)
    sp_file_raise_errno("rb_file_s_ftype", path ? path : "");
  return sp_mode_ftype(st.st_mode);
}
/* The `_real?` predicates test the real uid/gid, which is exactly what
   access(2) does; their plain counterparts test the effective ids, which needs
   AT_EACCESS. Routing both through access() would make File.readable? answer
   for the wrong identity in a setuid program. */
static sp_bool sp_file_access_eff(const char *path, int mode) {
  return faccessat(AT_FDCWD, path ? path : "", mode, AT_EACCESS) == 0;
}
sp_bool sp_file_readable(const char *path)   {SP_GC_ROOT_STR(path); sp_file_path_nil(path); return sp_file_access_eff(path, R_OK); }
sp_bool sp_file_writable(const char *path)   {SP_GC_ROOT_STR(path); sp_file_path_nil(path); return sp_file_access_eff(path, W_OK); }
sp_bool sp_file_executable(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path); return sp_file_access_eff(path, X_OK); }
sp_bool sp_file_readable_real(const char *path)   { sp_file_path_nil(path); return access(path ? path : "", R_OK) == 0; }
sp_bool sp_file_writable_real(const char *path)   { sp_file_path_nil(path); return access(path ? path : "", W_OK) == 0; }
sp_bool sp_file_executable_real(const char *path) { sp_file_path_nil(path); return access(path ? path : "", X_OK) == 0; }
sp_oint sp_file_size_q(const char *path) { if (!path) sp_raise_cls("TypeError", "no implicit conversion of nil into String");   /* Integer size, or nil for missing/empty */
  struct stat st;
  if (stat(path ? path : "", &st) != 0 || st.st_size == 0) return sp_oint_nil();
  return sp_oint_of((sp_int)st.st_size);
}
sp_bool sp_file_pipe(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return stat(path ? path : "", &st) == 0 && S_ISFIFO(st.st_mode);
}
/* An IO operand is tested by its descriptor even if its path has gone. */
static int sp_stat_handle_p(sp_File *f);
sp_bool sp_file_pipe_io(sp_File *io) {SP_GC_ROOT(io);
  if (!io) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  if (sp_stat_handle_p(io))
    sp_raise_cls("TypeError", "no implicit conversion of File::Stat into String");
  struct stat st;
  int r = fstat(sp_io_fd_use(io), &st);
  sp_io_fd_unuse(io);
  return r == 0 && S_ISFIFO(st.st_mode);
}
/* A path that stats as the descriptor of io does, also when its file has another name or none by now. */
const char *sp_io_fd_path(sp_File *io) {SP_GC_ROOT(io);
  SP_IO_OPEN(io);
  return sp_sprintf("/dev/fd/%d", fileno(io->fp));
}
static sp_bool sp_file_stat_arg(sp_File *io, const char *path, struct stat *st) {
  if (!io) { sp_file_path_nil(path); return stat(path ? path : "", st) == 0; }
  SP_IO_OPEN(io);
  return fstat(fileno(io->fp), st) == 0;
}
sp_bool sp_file_identical_io(sp_File *a, const char *pa, sp_File *b, const char *pb) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  struct stat sa, sb;
  if (!sp_file_stat_arg(a, pa, &sa) || !sp_file_stat_arg(b, pb, &sb)) return 0;
  return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}
sp_bool sp_file_identical(const char *a, const char *b) { sp_file_path_nil(a); sp_file_path_nil(b);
  struct stat sa, sb;
  if (stat(a ? a : "", &sa) != 0 || stat(b ? b : "", &sb) != 0) return 0;
  return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}
static const char *sp_file_realpath_raw(const char *path);
const char *sp_file_realpath(const char *path) { int bytes = sp_path_is_bytes(path); return sp_path_label(sp_file_realpath_raw(path), bytes); }
static const char *sp_file_realpath_raw(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  char buf[4096];
  if (!realpath(path ? path : "", buf))
    sp_file_raise_errno(errno == ENOENT ? "rb_check_realpath_internal" : "realpath_rec", path ? path : "");
  return sp_str_dup_external(buf);
}
/* realdirpath resolves every component but the last, so it answers for a name
   that does not exist yet -- where realpath raises Errno::ENOENT. */
const char *sp_file_realdirpath(const char *path) { sp_file_path_nil(path);
  const char *p = path ? path : "";
  char buf[4096];
  if (realpath(p, buf)) return sp_sprintf("%s", buf);
  char dir[4096];
#if defined(_WIN32)
  /* "\" separates too, and the directory of a name just under a root is
     the root: that of "C:/x" is "C:/", not "C:" (the working directory of
     drive C) */
  size_t rootn = sp_file_path_root_len(p);
  const char *slash = NULL;
  for (const char *q = p + rootn; *q; q++) if (*q == '/' || *q == '\\') slash = q;
  const char *base = slash ? slash + 1 : p + rootn;
  if (slash) snprintf(dir, sizeof dir, "%.*s", (int)(slash == p ? 1 : slash - p), p);   /* ("\x": "\") */
  else if (rootn) snprintf(dir, sizeof dir, "%.*s", (int)rootn, p);
  else snprintf(dir, sizeof dir, ".");
#else
  const char *slash = strrchr(p, '/');
  const char *base = slash ? slash + 1 : p;
  if (!slash) snprintf(dir, sizeof dir, ".");
  else if (slash == p) snprintf(dir, sizeof dir, "/");
  else snprintf(dir, sizeof dir, "%.*s", (int)(slash - p), p);
#endif
  if (!realpath(dir, buf))
    sp_file_raise_errno("realpath_rec", dir);
  if (!*base || strcmp(base, ".") == 0) return sp_sprintf("%s", buf);
  /* a root ("/", or "C:/" on Windows) ends with its separator */
  size_t bl = strlen(buf);
  if (bl && buf[bl - 1] == '/') return sp_sprintf("%s%s", buf, base);
  return sp_sprintf("%s/%s", buf, base);
}
#if defined(_WIN32)
/* "C:/" or "//server/share": "/x" is not, as in CRuby, since it names a
   different file on each drive */
sp_bool sp_file_absolute_path_p(const char *path) { sp_file_path_nil(path); return sp_file_path_root_len(path) > 1; }
#else
sp_bool sp_file_absolute_path_p(const char *path) { sp_file_path_nil(path); return path && path[0] == '/'; }  /* (#2988) */
#endif
sp_int sp_file_chown(const char *path, sp_int uid, sp_int gid) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);  /* -1 leaves that id unchanged; returns the path count (#2987) */
  if (chown(path ? path : "", (uid_t)uid, (gid_t)gid) != 0)
    sp_file_raise_errno("apply2files", path ? path : "");
  return 1;
}
static void sp_file_read_refuse_dir(FILE *fp, const char *path) {
  if (!sp_file_directory(path)) return;
  fclose(fp);
  sp_raise_cls("Errno::EISDIR", sp_sprintf("Is a directory @ io_fread - %s", path));
}
/* n bytes of the open fp, which is closed (the caller holds path) */
static const char *sp_file_read_bytes(FILE *fp, const char *path, sp_int n) {
  if (n < 0) {
    fclose(fp);
    sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
  }
  sp_file_read_refuse_dir(fp, path);
  char *r = sp_str_alloc(n);
  size_t got = SP_SIG_BLOCKING(fread(r, 1, (size_t)n, fp));
  fclose(fp);
  /* a length read at the end answers nil, as IO#read(n) does there */
  if (got == 0 && n > 0) return NULL;
  r[got] = 0;
  sp_str_set_len(r, got);
  sp_str_mark_binary(r);   /* a read with a length is bytes, as CRuby's */
  return r;
}
const char *sp_file_read_len(const char *path, sp_int n) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  FILE *fp = sp_fopen_waits(path ? path : "", "rb");
  if (!fp)
    sp_file_raise_errno("rb_sysopen", path ? path : "");
  return sp_file_read_bytes(fp, path, n);
}
static FILE *sp_file_open_at(const char *path, sp_int off) { sp_file_path_nil(path);
  if (off < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative offset %lld given", (long long)off));
  FILE *fp = sp_fopen_waits(path ? path : "", "rb");
  if (!fp) sp_file_raise_errno("rb_sysopen", path);
  if (fseeko(fp, (off_t)off, SEEK_SET) != 0) {
    fclose(fp);
    sp_file_raise_errno("rb_io_seek", path);
  }
  return fp;
}
const char *sp_file_read_at(const char *path, sp_int n, sp_int off) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  FILE *fp = sp_file_open_at(path, off);
  return sp_file_read_bytes(fp, path, n);
}
const char *sp_file_read_from(const char *path, sp_int off) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  FILE *fp = sp_file_open_at(path, off);
  sp_file_read_refuse_dir(fp, path);
  const char *r = sp_slurp_stream(fp);
  fclose(fp);
  if (sp_enc_default_ext_bin) sp_str_mark_binary((char *)r);
  return r;
}
const char *sp_file_read_o(const char *path, sp_oint n) { sp_file_path_nil(path);
  return n.nil ? sp_file_read(path) : sp_file_read_len(path, n.v);
}
/* File.read opens the file before it converts the length, so a missing
   file is named ahead of a length of the wrong kind */
void sp_file_read_open_check(const char *path) {SP_GC_ROOT_STR(path);
  FILE *fp = sp_fopen_waits(path ? path : "", "rb");
  if (!fp) sp_file_raise_errno("rb_sysopen", path);
  fclose(fp);
}
/* the offset of File.read (ArgumentError, before the open) or of
   File.binread (its seek's EINVAL, after the open) when it is negative */
void sp_file_read_offset_check(const char *path, sp_int off, int bin) {SP_GC_ROOT_STR(path);
  if (off >= 0) return;
  if (!bin) sp_raise_cls("ArgumentError", sp_sprintf("negative offset %lld given", (long long)off));
  errno = EINVAL;
  sp_file_raise_errno("rb_io_seek", path);
}
const char *sp_file_read_at_o(const char *path, sp_oint n, sp_int off) {
  return n.nil ? sp_file_read_from(path, off) : sp_file_read_at(path, n.v, off);
}
sp_int sp_file_chmod(sp_int mode, const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  if (chmod(path ? path : "", (mode_t)mode) != 0)
    sp_file_raise_errno("apply2files", path ? path : "");
  return 1;
}
/* File.lchmod / File.lchown: the change on the link itself, not on what it
   names. Linux keeps no mode on a link and refuses one (ENOTSUP); Windows
   has no such call, and CRuby's lchmod there is the NotImplementedError. */
sp_int sp_file_lchmod(sp_int mode, const char *path) {SP_GC_ROOT_STR(path);
#if defined(_WIN32)
  (void)mode;
  sp_raise_cls("NotImplementedError", "lchmod() function is unimplemented on this machine");
#else
  sp_file_path_check(path);
  if (fchmodat(AT_FDCWD, path, (mode_t)mode, AT_SYMLINK_NOFOLLOW) != 0) sp_file_raise_errno("apply2files", path);
#endif
  return 1;
}
sp_int sp_file_lchown(const char *path, sp_int uid, sp_int gid) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (lchown(path, (uid_t)uid, (gid_t)gid) != 0) sp_file_raise_errno("apply2files", path);
  return 1;
}
sp_int sp_file_truncate(const char *path, sp_int n) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (truncate(path, (off_t)n) != 0) sp_file_raise_errno("rb_file_s_truncate", path);
  return 0;
}
sp_int sp_file_write_at(const char *path, const char *data, sp_int off) {SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(data); sp_file_path_nil(path);
  int fd = sp_open_fifo_aware(path ? path : "", O_WRONLY | O_CREAT, 0666);
  if (fd < 0)
    sp_file_raise_errno("rb_sysopen", path ? path : "");
  size_t n = sp_str_byte_len(data ? data : sp_str_empty);
  ssize_t w = pwrite(fd, data ? data : "", n, (off_t)off);
  int err = errno;
  close(fd);
  if (w < 0) {
    errno = err;
    sp_file_raise_errno(off < 0 || err == ESPIPE ? "rb_io_seek" : "fptr_finalize_flush", path);
  }
  return (sp_int)w;
}
sp_int sp_file_write_mode(const char *path, const char *data, const char *mode) {SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(data); sp_file_path_nil(path);
  FILE *fp = sp_fopen_waits(path ? path : "", mode && mode[0] ? mode : "w");
  if (!fp)
    sp_file_raise_errno("rb_sysopen", path ? path : "");
  size_t n = sp_str_byte_len(data ? data : sp_str_empty);
  size_t w = fwrite(data ? data : "", 1, n, fp);
  int err = (w < n || ferror(fp)) ? (errno ? errno : EIO) : 0;
  if (fclose(fp) != 0 && !err) err = errno ? errno : EIO;
  if (err) {
    errno = err;
    sp_raise_cls(err == ENOSPC ? "Errno::ENOSPC" : "SystemCallError",
                 sp_sprintf("%s @ rb_sys_fail_on_write - %s", strerror(err), path ? path : ""));
    return 0;
  }
  return (sp_int)w;
}
sp_int sp_file_write_perm(const char *path, const char *data, const char *mode, sp_oint perm) {SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(data);SP_GC_ROOT_STR(mode); sp_file_path_nil(path);
  sp_File *f = sp_File_open_perm(path, mode, perm);
  SP_GC_ROOT(f);
  size_t n = sp_str_byte_len(data ? data : sp_str_empty);
  size_t w = fwrite(data ? data : "", 1, n, f->fp);
  int err = (w < n || ferror(f->fp) || fflush(f->fp) != 0) ? (errno ? errno : EIO) : 0;
  if (sp_File_close(f) != 0 && !err) err = errno ? errno : EIO;
  if (err) {
    errno = err;
    sp_raise_cls(err == ENOSPC ? "Errno::ENOSPC" : "SystemCallError",
                 sp_sprintf("%s @ rb_sys_fail_on_write - %s", strerror(err), path ? path : ""));
    return 0;
  }
  return (sp_int)w;
}
extern const char *sp_errno_class_name(int e);   /* lib/sp_exc.c: the Errno:: class for a C errno */
/* File.open(path, flags, perm): the flag word selects the fdopen mode; the
   permission bits reach open(2) only through this entry, so a created file
   carries the bits the caller asked for rather than 0666. */
static void sp_file_open_raise(const char *path) {
  int e = errno;
  sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s @ rb_sysopen - %s", strerror(e), path ? path : ""));
}
/* The descriptor of a FIFO open, blocking again: the O_NONBLOCK of the ask
   goes, so every read and write after this behaves as it did. */
static int sp_fifo_opened(int fd) {
  int g = fcntl(fd, F_GETFL);
  if (g >= 0) fcntl(fd, F_SETFL, g & ~O_NONBLOCK);
  return fd;
}

typedef struct {
  const char *path;
  int fl;
  int perm;
  volatile int fd;
  int err;
} sp_fifo_call_ctx;

static int sp_fifo_try_open(int unused_fd, void *p) {
  (void)unused_fd;
  sp_fifo_call_ctx *c = (sp_fifo_call_ctx *)p;
  int fd = open(c->path, c->fl, (mode_t)c->perm);
  if (fd >= 0) {
    c->fd = fd;
    c->err = 0;
    return 0;
  }
  int e = errno;
  if (e == EINTR) return 1;
  c->fd = -1;
  c->err = e;
  return 0;
}

static void sp_fifo_open_on_exc(void *p) {
  sp_fifo_call_ctx *c = (sp_fifo_call_ctx *)p;
  if (c->fd >= 0) {
    close(c->fd);
    c->fd = -1;
  }
}

/* A read-only open of a FIFO waits for a writer, as CRuby's does: the
   non-blocking form returns at once with or without one, and a read then
   meets the end of the file where CRuby's reader gets the writer's bytes.
   With one thread the real blocking open(2) runs under sp_sig_blocking_run,
   so it completes as soon as a writer connects (even before writing bytes)
   while Signal.trap procs run on the normal guarded stack and switch to the
   multi-threaded wait path if a trap spawns a thread. */
static int sp_fifo_open_read(const char *path, int fl, int perm) {
  SP_GC_ROOT_STR(path);
  SP_STACK_ASK(2048);
  if (!sp_sched_other_threads_live()) {
    sp_fifo_call_ctx c = { path, fl, perm, -1, 0 };
    if (!sp_sig_blocking_run(NULL, sp_fifo_try_open, sp_fifo_open_on_exc, &c)) {
      errno = c.err;
      return c.fd;
    }
    /* A trap proc spawned another thread: fall through to the mt path. */
  }
  /* (opened once and asked again on the one descriptor, as CRuby's reader
     holds the FIFO from its open on: a retry of the open by path met
     ENOENT once the program had deleted the FIFO under a reader still
     waiting, and the thread died of it at the program's end) */
  int fd = open(path, fl | O_NONBLOCK, (mode_t)perm);
  if (fd < 0) return -1;
  /* A Thread#kill or #raise wakes the wait, but is held back until the
     descriptor is closed. */
  sp_fiber_defer_inject();
  /* the parks below are one sleep to #status, awake between them or not
     (sp_sched_wait_span): CRuby's reader sleeps in open(2) throughout */
  sp_sched_wait_span(1);
  /* The descriptor itself says when to go on, and the thread sleeps in
     the scheduler until it does: readable once a writer has sent bytes,
     and on Linux hung up (POLLHUP) once a writer has come and gone, which
     a FIFO no writer ever opened is not. macOS reports no hangup, so there
     the open waits on past a writer that closes without sending a byte.
     Nothing is read here, so no byte is taken from a child handed the
     descriptor, and the thread is asleep the whole wait (Thread#status).
     The open answers at the writer's first byte or (on Linux) its close,
     not at its open: a writer that opens and waits for the reader before
     it writes is not met. */
  for (;;) {
    /* (inside a Fiber the thread resumed, a kill or raise waits on the thread's home fiber) */
    sp_Fiber *home = sp_fiber_current ? sp_thread_inject_home() : NULL;
    if (sp_fiber_current && (sp_fiber_inject_pending(sp_fiber_current) || (home && sp_fiber_inject_pending(home)))) {
      close(fd);
      sp_sched_wait_span(0);
      sp_fiber_undefer_inject();
      sp_fiber_fire_inject_if_pending();
      errno = EINTR;
      return -1;
    }
    struct pollfd pf = { fd, POLLIN, 0 };
    int pr = poll(&pf, 1, 0);
#if defined(__NetBSD__)
    /* NetBSD reports a FIFO no writer has opened hung up, as it does one
       whose writer has gone: with no byte to read, the thread sleeps and
       asks again, and the open waits past a writer that sends nothing, as
       on macOS */
    int avail = 0;
    if (pr > 0 && (pf.revents & POLLHUP) && ioctl(fd, FIONREAD, &avail) == 0 && avail == 0) {
      sp_sleep(0.01);
      continue;
    }
#endif
    if (pr > 0 && (pf.revents & (POLLIN | POLLHUP | POLLERR))) { sp_sched_wait_span(0); sp_fiber_undefer_inject(); return sp_fifo_opened(fd); }
    if (pr < 0 && errno != EINTR) { int e = errno; close(fd); sp_sched_wait_span(0); sp_fiber_undefer_inject(); errno = e; return -1; }
    /* (the IO layer's park, in both runtimes: the one without threads has
       no scheduler wait to link, and never comes here; with threads, a
       timed park, since a deferred inject that lands before the park leaves
       the thread parked until a writer comes) */
#ifdef SP_THREADS
    { extern int sp_sched_wait_io_timeout(int fd, short events, double timeout_s);
      sp_sched_wait_io_timeout(fd, POLLIN, 0.05); }
#else
    sp_io_wait_fd_readable(fd);
#endif
  }
}

/* open(2) on a FIFO waits for the other end, and it waits in the kernel with
   no descriptor to wait on. A green thread is pinned to its OS worker, so
   that one syscall stalls every green thread pinned there, including the one
   counting a Thread#join timeout down: the reproducer in #4394 printed
   nothing at all, not even the join's answer.

   O_NONBLOCK is the door out. A read-only open of a FIFO returns at once with
   or without a writer, and a write-only one answers ENXIO rather than waiting,
   which turns the wait into a loop this side of the kernel where the other
   green threads can run. The flag is cleared before the handle is built, so
   every read and write after this behaves exactly as it did -- and they park
   rather than pin, because sp_io_parkable has counted a FIFO since #4307.

   stat(2) does not block on a FIFO, so asking first is safe. Anything else,
   including a path that does not exist yet, opens exactly as before and pays
   one stat: no other shape inherits O_NONBLOCK's different answers. */
void sp_sig_after_wait(void);   /* (below, beside Signal.trap) */
int sp_open_fifo_aware(const char *path, int fl, int perm) {
  struct stat st;
  /* (a FIFO opened with File::NONBLOCK answers as open(2) does: ENXIO for
     a writer with no reader) */
  if (stat(path, &st) != 0 || !S_ISFIFO(st.st_mode) || (fl & O_NONBLOCK))
    return open(path, fl, (mode_t)perm);
  if ((fl & O_ACCMODE) == O_RDONLY) return sp_fifo_open_read(path, fl, perm);
  SP_STACK_ASK(2048);
  for (int spans = 0;; spans = 1) {
    int fd = open(path, fl | O_NONBLOCK, (mode_t)perm);
    if (fd >= 0) {
      if (spans) sp_sched_wait_span(0);
      int g = fcntl(fd, F_GETFL);
      if (g >= 0) fcntl(fd, F_SETFL, g & ~O_NONBLOCK);
      return fd;
    }
    /* ENXIO on a write-only open is the one answer the non-blocking form
       invents: "no reader yet". Every other errno is the caller's, and is
       the same errno the blocking form would have given. */
    if (!(errno == ENXIO && (fl & O_ACCMODE) == O_WRONLY)) { int e = errno; if (spans) sp_sched_wait_span(0); errno = e; return -1; }
    /* (the sleeps are one wait to #status, as the reader's parks are) */
    if (!spans) sp_sched_wait_span(1);
    /* The wait is a sleep of the scheduler: the green thread parks, so the
       other threads run on this worker meanwhile, and the worker parks at
       the barrier of a collection another worker starts. A Thread.pass and
       a plain nanosleep did neither when nothing else was runnable here,
       and a collector waiting for this worker waited for good, while the
       thread that was to start the reader waited for the collection. */
    sp_sleep(0.001);
    sp_sig_after_wait();   /* (a trap proc runs while the open waits, as CRuby's) */
  }
}
/* fopen(3) through sp_open_fifo_aware: a FIFO's open waits as File.open's
   does, running a trap proc while it waits (sp_fifo_open_read) and letting
   the other green threads run. A mode File.open does not read goes to
   fopen as it is. */
FILE *sp_fopen_waits(const char *path, const char *mode) {
  int fl = sp_io_mode_open_flags(mode);
  if (fl < 0) return fopen(path, mode);
  int fd = sp_open_fifo_aware(path, fl, 0666);
  if (fd < 0) return NULL;
  FILE *fp = fdopen(fd, sp_io_fdopen_mode(fl));
  if (!fp) { int e = errno; close(fd); errno = e; }
  return fp;
}
sp_File *sp_File_open_flags_perm(const char *path, sp_int fl, sp_oint perm) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  path = sp_str_keep(path);   /* (the File keeps its path: a copy of a live payload, sp_str_keep) */
  int fd = sp_open_fifo_aware(path ? path : "", (int)fl | O_CLOEXEC, (int)(perm.nil ? 0666 : perm.v));
  if (fd < 0) sp_file_open_raise(path);
  int acc = (int)fl & O_ACCMODE;
  const char *m = (acc == O_RDONLY) ? "r"
                : (acc == O_WRONLY) ? (((int)fl & O_APPEND) ? "a" : "w")
                : (((int)fl & O_APPEND) ? "a+" : "r+");
  sp_File *f = sp_io_fdopen(fd, m);
  f->path = path;
  f->is_file = 1;
  return f;
}
sp_File *sp_File_open_flags(const char *path, sp_int fl) { sp_file_path_nil(path);
  return sp_File_open_flags_perm(path, fl, sp_oint_of(0666));
}
/* File.open(path, "w", perm): the mode string selects the open(2) flags the
   way fopen(3) reads it -- `+` for read-write, `x` for exclusive creation --
   so the permission bits reach the syscall as they do for the flag-word
   form. The mode is checked before the file is opened, so a bad one raises
   CRuby's ArgumentError and leaves no descriptor behind. A nil perm is
   CRuby's default, 0666. */
static int sp_io_mode_enc(const char *name);
static int sp_io_mode_ext_enc(const char *name);
sp_File *sp_File_open_extra(const char *path, const char *mode, sp_oint perm, sp_int flags) {SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(mode); sp_file_path_nil(path);
  path = sp_str_keep(path);   /* (the File keeps its path: a copy of a live payload, sp_str_keep) */
  const char *m = mode && mode[0] ? mode : "r";
  int base_fl = sp_io_mode_open_flags(m);   /* the grammar IO#reopen reads too (lib/sp_io.c) */
  if (base_fl < 0) { sp_raise_cls("ArgumentError", sp_sprintf("invalid access mode %s", m)); return NULL; }
  int fl = base_fl | (int)flags;
  int fd = sp_open_fifo_aware(path ? path : "", fl | O_CLOEXEC, (int)(perm.nil ? 0666 : perm.v));
  if (fd < 0) sp_file_open_raise(path);
  /* fdopen reads its own mode grammar ("wx+" is write-only to it): hand it
     the access mode the flag word says, as the flags form does */
  const char *sm = sp_io_fdopen_mode(fl);
  sp_File *f = sp_io_fdopen(fd, sm);
  f->path = sp_str_retained(path);
  const char *ext = strchr(m, ':');
  if ((fl & (O_ACCMODE | O_APPEND | O_TRUNC)) != (base_fl & (O_ACCMODE | O_APPEND | O_TRUNC))) {
    SP_GC_ROOT(f);
    int bin = memchr(m, 'b', ext ? (size_t)(ext - m) : strlen(m)) != NULL;
    f->mode = sp_sprintf("%s%s%s", sm, bin ? "b" : "", ext ? ext : "");
    sp_gc_wb((void *)f);
  } else {
    f->mode = m;
  }
  f->is_file = 1;
  /* "r:utf-8": an external encoding in the mode is the handle's, whatever
     Encoding.default_external is */
  if (ext) {
    int e = sp_io_mode_ext_enc(ext + 1);
    if (e >= 0) f->ext_enc = (unsigned char)e;
  }
  return f;
}
sp_File *sp_File_open_perm(const char *path, const char *mode, sp_oint perm) {
  return sp_File_open_extra(path, mode, perm, 0);
}
sp_File *sp_File_with_enc(sp_File *f, int e) { f->ext_enc = (unsigned char)e; return f; }
void sp_file_stat_scan(void *p) {
  sp_File *f = (sp_File *)p;
  if (f->path) sp_mark_string(f->path);
  if (f->mode) sp_mark_string(f->mode);
}
/* File::Stat#== is Comparable's, over <=>, which File::Stat defines on the
   modification time: two stats of one unchanged file are equal, and a stat
   handle is never equal to an open stream. Any other pair of handles compares
   by identity (Object#==). */
static int sp_stat_handle_p(sp_File *f) {
  return f && f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0);
}
static int sp_stat_read(sp_File *f, struct stat *st);
static int sp_stat_handle_mtime(sp_File *f, struct stat *st) {
  return sp_stat_read(f, st) == 0;
}
sp_bool sp_io_eq(sp_File *a, sp_File *b) {
  if (a == b) return TRUE;
  if (!sp_stat_handle_p(a) || !sp_stat_handle_p(b)) return FALSE;
  struct stat sa, sb;
  if (!sp_stat_handle_mtime(a, &sa) || !sp_stat_handle_mtime(b, &sb)) return FALSE;
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  return sa.st_mtimespec.tv_sec == sb.st_mtimespec.tv_sec && sa.st_mtimespec.tv_nsec == sb.st_mtimespec.tv_nsec;
#else
  return sa.st_mtim.tv_sec == sb.st_mtim.tv_sec && sa.st_mtim.tv_nsec == sb.st_mtim.tv_nsec;
#endif
}
/* Object#<=> on a handle against any operand (boxed): 0 for the same object,
   nil otherwise -- except two File::Stat handles, which Comparable orders by
   modification time, the reading sp_io_eq takes for ==. A NULL handle is nil,
   which is 0 against nil and nil against everything else. The answer is an
   Integer or nil, boxed. */
sp_RbVal sp_io_cmp(sp_File *a, sp_RbVal other) {
  if (other.tag == SP_TAG_NIL) return a ? sp_box_nil() : sp_box_int(0);
  if (other.tag != SP_TAG_OBJ || other.cls_id != SP_BUILTIN_IO) return sp_box_nil();
  sp_File *b = (sp_File *)other.v.p;
  if (a == b) return sp_box_int(0);
  if (!sp_stat_handle_p(a) || !sp_stat_handle_p(b)) return sp_box_nil();
  struct stat sa, sb;
  if (!sp_stat_handle_mtime(a, &sa) || !sp_stat_handle_mtime(b, &sb)) return sp_box_nil();
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  struct timespec ma = sa.st_mtimespec, mb = sb.st_mtimespec;
#else
  struct timespec ma = sa.st_mtim, mb = sb.st_mtim;
#endif
  if (ma.tv_sec != mb.tv_sec) return sp_box_int(ma.tv_sec < mb.tv_sec ? -1 : 1);
  return sp_box_int(ma.tv_nsec < mb.tv_nsec ? -1 : ma.tv_nsec > mb.tv_nsec ? 1 : 0);
}
/* Object#to_s on a handle: #<Class:0xADDR> under the class the handle presents
   as -- a stat handle is a File::Stat, and sp_io_kind_name tells File, IO and
   the socket classes apart. #inspect keeps the handle's own render. A NULL
   handle is nil, whose to_s is the empty string. */
const char *sp_io_to_s(sp_File *f) {
  if (!f) return SPL("");
  return sp_sprintf("#<%s:0x%016llx>", sp_stat_handle_p(f) ? "File::Stat" : sp_io_kind_name(f),
                    (unsigned long long)(uintptr_t)f);
}
/* What a File::Stat keeps after its handle: the struct stat and, read at the
   same time, the birth time. */
typedef struct {
  struct stat st;
  sp_Time btime;   /* the birth time, when has_btime */
  int has_btime;   /* 0: the platform or the filesystem keeps none */
} sp_stat_snap;
static sp_stat_snap *sp_stat_snap_of(sp_File *f) { return (sp_stat_snap *)(void *)(f + 1); }
/* The birth time of the file open on fd, whose fstat(2) is st: 1 with *out
   set, 0 when there is none to read, -1 with errno set when asking failed. */
static int sp_fd_btime(int fd, const struct stat *st, sp_Time *out) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  (void)fd;
  *out = (sp_Time){(int64_t)st->st_birthtimespec.tv_sec, (int32_t)st->st_birthtimespec.tv_nsec, 0};
  return 1;
#elif defined(__linux__) && defined(STATX_BTIME) && !(defined(__ANDROID__) && __ANDROID_API__ < 30)
  (void)st;
  struct statx stx;
  if (statx(fd, "", AT_EMPTY_PATH | AT_STATX_SYNC_AS_STAT, STATX_BTIME, &stx) != 0) return -1;
  if (!(stx.stx_mask & STATX_BTIME)) return 0;
  *out = (sp_Time){(int64_t)stx.stx_btime.tv_sec, (int32_t)stx.stx_btime.tv_nsec, 0};
  return 1;
#elif defined(_WIN32)
  (void)fd;
  *out = (sp_Time){(int64_t)st->st_birthtim.tv_sec, (int32_t)st->st_birthtim.tv_nsec, 0};
  return 1;
#else
  (void)fd; (void)st; (void)out;
  return 0;
#endif
}
/* stat(2) of path, or lstat(2) when nofollow, with the birth time. On Linux
   one statx(2) gives both: a second call could read the birth time of a file
   renamed over the path in between. Like stat(2), it mounts nothing. */
static int sp_path_stat(const char *path, int nofollow, sp_stat_snap *snap) {
  struct stat *st = &snap->st;
#if defined(__linux__) && defined(STATX_BTIME) && !(defined(__ANDROID__) && __ANDROID_API__ < 30)
  struct statx stx;
  if (statx(AT_FDCWD, path, AT_STATX_SYNC_AS_STAT | AT_NO_AUTOMOUNT | (nofollow ? AT_SYMLINK_NOFOLLOW : 0),
            STATX_BASIC_STATS | STATX_BTIME, &stx) != 0) return -1;
  st->st_dev = makedev(stx.stx_dev_major, stx.stx_dev_minor);
  st->st_ino = stx.stx_ino;
  st->st_mode = stx.stx_mode;
  st->st_nlink = stx.stx_nlink;
  st->st_uid = stx.stx_uid;
  st->st_gid = stx.stx_gid;
  st->st_rdev = makedev(stx.stx_rdev_major, stx.stx_rdev_minor);
  st->st_size = (off_t)stx.stx_size;
  st->st_blksize = stx.stx_blksize;
  st->st_blocks = (blkcnt_t)stx.stx_blocks;
  st->st_atim = (struct timespec){ .tv_sec = stx.stx_atime.tv_sec, .tv_nsec = stx.stx_atime.tv_nsec };
  st->st_mtim = (struct timespec){ .tv_sec = stx.stx_mtime.tv_sec, .tv_nsec = stx.stx_mtime.tv_nsec };
  st->st_ctim = (struct timespec){ .tv_sec = stx.stx_ctime.tv_sec, .tv_nsec = stx.stx_ctime.tv_nsec };
  snap->has_btime = (stx.stx_mask & STATX_BTIME) != 0;
  if (snap->has_btime)
    snap->btime = (sp_Time){(int64_t)stx.stx_btime.tv_sec, (int32_t)stx.stx_btime.tv_nsec, 0};
#else
  if ((nofollow ? lstat(path, st) : stat(path, st)) != 0) return -1;
  snap->has_btime = sp_fd_btime(-1, st, &snap->btime) > 0;
#endif
  return 0;
}
/* Which struct stat an accessor below reads. A File::Stat answers the one it
   kept when it was made; an open File or IO itself (File#size, File#mtime,
   ...) is fstat(2)ed now, as CRuby reads them from the descriptor -- its path
   may have been renamed or unlinked since the open. */
static int sp_stat_read(sp_File *f, struct stat *st) {
  if (!f) { errno = ENOENT; return -1; }
  if (f->stat_snap) { *st = sp_stat_snap_of(f)->st; return 0; }
  int fd = sp_io_fd_use(f);
  int r = fstat(fd, st);
  sp_io_fd_unuse(f);
  return r;
}
static sp_File *sp_stat_handle_new(const char *mode, const sp_stat_snap *snap) {
  sp_File *h = (sp_File *)sp_gc_alloc(sizeof(sp_File) + sizeof(sp_stat_snap), NULL, sp_file_stat_scan);
  h->fp = NULL;
  h->path = sp_str_empty;
  h->mode = mode;
  h->lineno = 0;
  *sp_stat_snap_of(h) = *snap;
  h->stat_snap = 1;
  return h;
}
sp_File *sp_file_stat_handle(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  sp_stat_snap snap = {0};
  /* the errno's own class and message, as File.atime and File.mtime raise */
  if (sp_path_stat(path ? path : "", 0, &snap) != 0) sp_file_raise_errno("rb_file_s_stat", path ? path : "");
  return sp_stat_handle_new((&("\xff" "stat")[1]), &snap);
}
/* File.lstat / File#lstat: like stat, but describing the link itself when the
   final component is a symlink. (#2986) */
sp_File *sp_file_lstat_handle(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  sp_stat_snap snap = {0};
  if (sp_path_stat(path ? path : "", 1, &snap) != 0) sp_file_raise_errno("rb_file_s_lstat", path ? path : "");
  return sp_stat_handle_new((&("\xff" "lstat")[1]), &snap);
}
/* IO#stat: fstat(2) of the descriptor, kept in the handle it answers, as
   CRuby's File::Stat is a copy of the struct. Stating the path instead
   described whatever file the path names now, not the open one. */
sp_File *sp_io_stat_handle(sp_File *f) {SP_GC_ROOT(f);
  sp_stat_snap snap = {0};
  int fd = sp_io_fd_use(f);
  int r = fstat(fd, &snap.st);
  snap.has_btime = r == 0 && sp_fd_btime(fd, &snap.st, &snap.btime) > 0;
  sp_io_fd_unuse(f);
  if (r != 0)
    sp_file_raise_errno("rb_io_stat", (f->path && f->path[0] != '<') ? f->path : "");
  return sp_stat_handle_new((&("\xff" "stat")[1]), &snap);
}
/* File#birthtime and File::Stat#birthtime. An open File asks its
   descriptor, as CRuby does, and a File::Stat answers the birth time it
   kept. */
sp_Time sp_io_birthtimev(sp_File *f) {SP_GC_ROOT(f);
  sp_Time bt = {0, 0, 0};
  int r;
  if (f && f->stat_snap) {
    sp_stat_snap *snap = sp_stat_snap_of(f);
    bt = snap->btime; r = snap->has_btime;
  } else {
    struct stat st;
    int fd = sp_io_fd_use(f);
    r = fstat(fd, &st) != 0 ? -1 : sp_fd_btime(fd, &st, &bt);
    sp_io_fd_unuse(f);
  }
  if (r < 0) sp_file_raise_errno("rb_file_birthtime", (f && f->path) ? f->path : "");
  if (r == 0) {
    sp_raise_cls("NotImplementedError", "birthtime() function is unimplemented on this filesystem");
    return (sp_Time){0, 0, 0};
  }
  return bt;
}
sp_Time *sp_io_birthtime(sp_File *f) { return sp_time_ref(sp_io_birthtimev(f)); }
/* File#chmod and File#chown: fchmod(2) / fchown(2) of the descriptor, as
   CRuby changes the open file and not whatever its path names now. */
sp_int sp_File_chmod(sp_File *f, sp_int mode) {SP_GC_ROOT(f);
  int fd = sp_io_fd_use(f);
  int r = fchmod(fd, (mode_t)mode);
  sp_io_fd_unuse(f);
  if (r != 0)
    sp_file_raise_errno("rb_file_chmod", (f->path && f->path[0] != '<') ? f->path : "");
  return 0;
}
sp_int sp_File_chown(sp_File *f, sp_int uid, sp_int gid) {SP_GC_ROOT(f);
  int fd = sp_io_fd_use(f);
  int r = fchown(fd, (uid_t)uid, (gid_t)gid);
  sp_io_fd_unuse(f);
  if (r != 0)
    sp_file_raise_errno("rb_file_chown", (f->path && f->path[0] != '<') ? f->path : "");
  return 0;
}
/* One stat(2) field by index, so File::Stat's numeric accessors need one
   runtime entry rather than a dozen. 0=uid 1=gid 2=nlink 3=dev 4=ino
   5=blksize 6=blocks 7=rdev 8=dev_major 9=dev_minor 10=world_readable?
   11=world_writable? (the permission bits when others may read or write,
   else nil). nil when the stat itself fails, or for 8 and 9 where the
   platform has no major/minor. */
static sp_int sp_stat_field_n(sp_File *f, sp_int which, int *ok);
sp_oint sp_stat_field(sp_File *f, sp_int which) {SP_GC_ROOT(f); int ok = 1; sp_int n = sp_stat_field_n(f, which, &ok); return ok ? sp_oint_of(n) : sp_oint_nil(); }
static sp_int sp_stat_field_n(sp_File *f, sp_int which, int *ok) {SP_GC_ROOT(f);
  struct stat st;
  int r = sp_stat_read(f, &st);
  if (r != 0) { *ok = 0; return 0; }
  switch (which) {
    case 0: return (sp_int)st.st_uid;
    case 1: return (sp_int)st.st_gid;
    case 2: return (sp_int)st.st_nlink;
    case 3: return (sp_int)st.st_dev;
    case 4: return (sp_int)st.st_ino;
    case 5: return (sp_int)st.st_blksize;
    case 6: return (sp_int)st.st_blocks;
    case 8:
#if defined(major)
      return (sp_int)(unsigned int)major(st.st_dev);
#else
      *ok = 0; return 0;
#endif
    case 9:
#if defined(minor)
      return (sp_int)(unsigned int)minor(st.st_dev);
#else
      *ok = 0; return 0;
#endif
    case 10:
    case 11: {
      mode_t bit = which == 10 ? S_IROTH : S_IWOTH;
      if (!(st.st_mode & bit)) { *ok = 0; return 0; }
      return (sp_int)(st.st_mode & 0777);
    }
    default: return (sp_int)st.st_rdev;
  }
}
/* The TIME accessors of File::Stat, reading the struct the handle kept.
   Like the type predicates below, these went through the path
   helpers -- sp_filev_mtime(path) always stat(2)s -- so an lstat handle
   reported the TARGET's times and File.lutime was invisible through it
   (#4616). birthtime is sp_io_birthtimev: the plain struct here does not
   carry it portably. Kinds: 0=mtime 1=atime 2=ctime. */
sp_Time sp_statv_handle_time(sp_File *f, sp_int kind) {SP_GC_ROOT(f);
  struct stat st;
  int r = sp_stat_read(f, &st);
  if (r != 0) {
    sp_file_raise_errno("rb_file_s_mtime", (f && f->path) ? f->path : "");
    return (sp_Time){0, 0, 0};
  }
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
  struct timespec ts = kind == 1 ? st.st_atimespec : kind == 2 ? st.st_ctimespec : st.st_mtimespec;
#else
  struct timespec ts = kind == 1 ? st.st_atim : kind == 2 ? st.st_ctim : st.st_mtim;
#endif
  return (sp_Time){(int64_t)ts.tv_sec, (int32_t)ts.tv_nsec, 0};
}
/* The TYPE predicates of File::Stat. These used to be answered from the
   handle's PATH -- sp_file_symlink(path), sp_file_file(path) -- which throws
   away which of stat(2) and lstat(2) made the handle: `File.stat(link)`
   answered symlink? true (the path helper lstats) and `File.lstat(link)`
   answered file? true (that one stats), both backwards (#4616). Read the
   struct once, the way every other accessor here picks it. Kinds: 0=file?
   1=directory? 2=symlink? 3=owned? 4=grpowned? 5=setuid? 6=setgid?
   7=sticky? 8=socket?. */
sp_int sp_stat_type_pred(sp_File *f, sp_int kind) {SP_GC_ROOT(f);
  struct stat st;
  int r = sp_stat_read(f, &st);
  if (r != 0) return 0;
  switch (kind) {
    case 0: return S_ISREG(st.st_mode) ? 1 : 0;
    case 1: return S_ISDIR(st.st_mode) ? 1 : 0;
    case 2: return S_ISLNK(st.st_mode) ? 1 : 0;
    case 3: return st.st_uid == geteuid() ? 1 : 0;
    case 4: return st.st_gid == getegid() ? 1 : 0;
    case 5: return (st.st_mode & S_ISUID) ? 1 : 0;
    case 6: return (st.st_mode & S_ISGID) ? 1 : 0;
    case 7: return (st.st_mode & S_ISVTX) ? 1 : 0;
    default: return S_ISSOCK(st.st_mode) ? 1 : 0;
  }
}
/* Real/effective primary groups and supplementary groups, as CRuby tests them. */
static sp_bool sp_stat_group_member(gid_t gid) {
  if (gid == getgid() || gid == getegid()) return 1;
  int n = getgroups(0, NULL);
  if (n <= 0) return 0;
  gid_t *groups = (gid_t *)malloc((size_t)n * sizeof(gid_t));
  if (!groups) return 0;
  n = getgroups(n, groups);
  sp_bool found = 0;
  for (int i = 0; i < n; i++) if (groups[i] == gid) { found = 1; break; }
  free(groups);
  return found;
}
/* Whether the uid (the real or the effective one) may read, write or execute what st describes, given
   that access's owner, group and other bits, as CRuby's File::Stat tests it:
   root may read and write anything and execute what any x bit allows; else
   the owner's bits, a member's group bits, or the other bits decide. */
static sp_bool sp_stat_access(uid_t uid, const struct stat *st, mode_t usr, mode_t grp, mode_t oth) {
  /* root: any read or write; an execute only where some x bit allows it */
  if (uid == 0) return usr != S_IXUSR || (st->st_mode & (usr | grp | oth)) != 0;
  if (uid == st->st_uid) return (st->st_mode & usr) != 0;
  if (sp_stat_group_member(st->st_gid)) return (st->st_mode & grp) != 0;
  return (st->st_mode & oth) != 0;
}
/* (dev_t is a signed int on macOS) */
#define SP_DEV_BITS(d) (sizeof(d) == 4 ? (unsigned long long)(uint32_t)(d) : (unsigned long long)(d))
/* File::Stat#inspect: the fields as CRuby lists them. NULL for a handle that is no File::Stat. */
const char *sp_stat_inspect(sp_File *f) {SP_GC_ROOT(f);
  struct stat st;
  if (!sp_stat_handle_p(f) || sp_stat_read(f, &st) != 0) return NULL;
#if defined(__APPLE__)
  const struct timespec at[4] = { st.st_atimespec, st.st_mtimespec, st.st_ctimespec, st.st_birthtimespec };
#elif defined(_WIN32)
  const struct timespec at[3] = { { st.st_atime, 0 }, { st.st_mtime, 0 }, { st.st_ctime, 0 } };
#else
  const struct timespec at[3] = { st.st_atim, st.st_mtim, st.st_ctim };
#endif
  static const char *const names[] = { "atime", "mtime", "ctime", "birthtime" };
  const char *s = sp_sprintf("#<File::Stat dev=0x%llx, ino=%llu, mode=0%lo, nlink=%llu, uid=%lu, gid=%lu, rdev=0x%llx, size=%lld",
                             SP_DEV_BITS(st.st_dev), (unsigned long long)st.st_ino, (unsigned long)st.st_mode,
                             (unsigned long long)st.st_nlink, (unsigned long)st.st_uid, (unsigned long)st.st_gid,
                             SP_DEV_BITS(st.st_rdev), (long long)st.st_size);
  SP_GC_ROOT_STR(s);
#if !defined(_WIN32)
  s = sp_sprintf("%s, blksize=%lld, blocks=%lld", s, (long long)st.st_blksize, (long long)st.st_blocks);
#endif
  for (size_t i = 0; i < sizeof at / sizeof at[0]; i++) {
    sp_Time t = { 0, 0, 0 };
    t.tv_sec = at[i].tv_sec;
    t.tv_nsec = (int32_t)at[i].tv_nsec;
    const char *text = sp_timev_inspect_v(t);
    SP_GC_ROOT_STR(text);
    s = sp_sprintf("%s, %s=%s", s, names[i], text);
  }
  return sp_sprintf("%s>", s);
}
/* The mode-derived predicates of File::Stat that no path helper covers. Kinds:
   0=pipe? 1=zero? 2=readable? 3=writable? 4=executable? 5=blockdev?
   6=chardev? 8=executable_real? 9=readable_real? 10=writable_real?
   (7, size?, is sp_stat_size_q). */
sp_int sp_stat_pred(sp_File *f, sp_int kind) {SP_GC_ROOT(f);
  struct stat st;
  int r = sp_stat_read(f, &st);
  if (r != 0) return 0;
  switch (kind) {
    case 0: return S_ISFIFO(st.st_mode) ? 1 : 0;
    case 1: return st.st_size == 0 ? 1 : 0;
    case 2: return sp_stat_access(geteuid(), &st, S_IRUSR, S_IRGRP, S_IROTH);
    case 3: return sp_stat_access(geteuid(), &st, S_IWUSR, S_IWGRP, S_IWOTH);
    case 4: return sp_stat_access(geteuid(), &st, S_IXUSR, S_IXGRP, S_IXOTH);
    case 5: return S_ISBLK(st.st_mode) ? 1 : 0;
    case 6: return S_ISCHR(st.st_mode) ? 1 : 0;
    case 8: return sp_stat_access(getuid(), &st, S_IXUSR, S_IXGRP, S_IXOTH);
    case 9: return sp_stat_access(getuid(), &st, S_IRUSR, S_IRGRP, S_IROTH);
    case 10: return sp_stat_access(getuid(), &st, S_IWUSR, S_IWGRP, S_IWOTH);
    default: return 0;
  }
}
/* File::Stat#size?: the size when the stat succeeds and it is not 0, else nil (was kind 7) */
sp_oint sp_stat_size(sp_File *f);
sp_oint sp_stat_size_q(sp_File *f) {SP_GC_ROOT(f);
  sp_oint n = sp_stat_size(f);
  return (n.nil || n.v == 0) ? sp_oint_nil() : n;
}
/* File#truncate(n): ftruncate(2) on the open descriptor, which is what CRuby
   does -- the class-method form truncates by path and cannot serve a handle
   whose path is gone or absent. Buffered bytes are flushed first so the file
   is cut at the size the program believes it has written. */
/* File#size on a handle: fstat(2) of the descriptor, as CRuby reads it --
   the path may have been renamed or unlinked since the open. The flush
   and the fstat hold a use of the handle, as the typed File#size does
   (sp_stat_size), so the two give one answer and one error. */
sp_int sp_File_size(sp_File *f) {SP_GC_ROOT(f);
  sp_io_flush_for_size(f);
  struct stat st;
  int fd = sp_io_fd_use(f);
  int r = fstat(fd, &st);
  sp_io_fd_unuse(f);
  if (r != 0) sp_file_raise_errno("rb_file_size", f->path ? f->path : "");
  if ((off_t)(sp_int)st.st_size != st.st_size) {
    sp_raise_cls("RangeError", "file size out of range for Integer");
    return 0;
  }
  return (sp_int)st.st_size;
}
sp_int sp_File_truncate(sp_File *f, sp_int n) {SP_GC_ROOT(f);
  SP_IO_OPEN(f);
  if (!f || !f->fp) sp_raise_cls("IOError", "closed stream");
  FILE *fp = sp_io_enter(f);
  fflush(fp);
  int r = ftruncate(fileno(fp), (off_t)n);
  sp_io_leave(f);
  if (r != 0)
    sp_raise_cls("Errno::EINVAL", "Invalid argument @ rb_file_truncate");
  return 0;
}
sp_oint sp_stat_size(sp_File *f) {SP_GC_ROOT(f);
  struct stat st;
  /* File#size counts the bytes written and still buffered */
  if (f && !f->stat_snap) sp_io_flush_for_size(f);
  int r = sp_stat_read(f, &st);
  return r == 0 ? sp_oint_of((sp_int)st.st_size) : sp_oint_nil();
}
sp_int sp_stat_mode(sp_File *f) {SP_GC_ROOT(f);
  struct stat st;
  int r = sp_stat_read(f, &st);
  return r == 0 ? (sp_int)st.st_mode : 0;
}
const char *sp_stat_ftype(sp_File *f) {SP_GC_ROOT(f);
  struct stat st;
  return sp_stat_read(f, &st) == 0 ? sp_mode_ftype(st.st_mode) : sp_str_empty;
}
sp_int sp_file_stat_mode(const char *path) {
  struct stat st;
  if (stat(path ? path : "", &st) != 0) return 0;
  return (sp_int)st.st_mode;
}
/* File.fnmatch: the matcher is sp_fnm_match, above Dir.glob, which shares it. */
typedef struct { const char *path; int flags; } sp_fnm_ctx;
static int sp_fnm_each(const char *pattern, void *ctx) {
  sp_fnm_ctx *f = (sp_fnm_ctx *)ctx;
  return sp_fnm_match(pattern, f->path, f->flags) || sp_glob_bad;
}
sp_bool sp_file_fnmatch(const char *pat, const char *path, sp_int flags) { sp_file_path_nil(path);
  int fl = (int)flags;
  if (!pat) pat = "";
  if (!path) path = "";
  if (fl & SP_FNM_EXTGLOB) {
    sp_fnm_ctx f = { path, fl };
    /* the expansion's buffers are freed before the matcher's error is raised */
    sp_glob_start();
    int r = sp_brace_expand(pat, !(fl & SP_FNM_NOESCAPE), sp_fnm_each, &f);
    sp_glob_finish();
    return r != 0;
  }
  return sp_fnm_match(pat, path, fl) != 0;
}
sp_StrArray *sp_file_split(const char *path) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  sp_StrArray_push_e(a, sp_String_new_shared(sp_file_dirname(path)));
  sp_StrArray_push_e(a, sp_String_new_shared(sp_file_basename(path)));
  return a;
}
sp_bool sp_file_zero(const char *path) { sp_file_path_nil(path);
  struct stat st;
  if (stat(path ? path : "", &st) != 0) return 0;
  if (S_ISDIR(st.st_mode)) return 0;
  return st.st_size == 0;
}
/* File.dirname: the separators at the end of the path go first, as CRuby
   drops them ("/usr/bin/" is in "/usr"), then the last part and the
   separators before it ("a/b///c" is in "a/b"); a path of separators is
   the root, one with no separator left is ".". */
#if defined(_WIN32)
#define SP_DIRNAME_SEP(c) ((c) == '/' || (c) == '\\')   /* a backslash separates on Windows too */
#else
#define SP_DIRNAME_SEP(c) ((c) == '/')
#endif
static const char *sp_file_dirname_raw(const char *path);
const char *sp_file_dirname(const char *path) { sp_file_path_check(path); int enc = sp_str_encoding_mode_of(path); return sp_path_part(sp_file_dirname_raw(path), enc); }
static const char *sp_file_dirname_raw(const char *path) {SP_GC_ROOT_STR(path);
  size_t len = strlen(path);
  while (len > 1 && SP_DIRNAME_SEP(path[len - 1])) len--;
#if defined(_WIN32)
  /* A drive's root ("C:/", "C:/x") or a share's ("//server/share",
     "//server/share/x") is the dirname of the root and of a name just
     under it, spelled as File.expand_path spells the root alone. */
  size_t rn = sp_file_path_root_len(path), rshown = sp_file_path_root_shown(path, rn);
#define SP_DIRNAME_ROOT() do { char *r = sp_str_alloc((sp_int)rshown); memcpy(r, path, rshown); r[rshown] = 0; return r; } while (0)
  if (rn > 1 && len <= rn) SP_DIRNAME_ROOT();
#endif
  const char *s = NULL;
  for (size_t i = len; i > 0; i--) if (SP_DIRNAME_SEP(path[i - 1])) { s = path + i - 1; break; }
  if (!s) {
#if defined(_WIN32)
    /* "C:x" is in the working directory of drive C: "C:." */
    if (sp_file_path_drive_rel(path)) { char *r = sp_str_alloc(3); r[0] = path[0]; r[1] = ':'; r[2] = '.'; r[3] = 0; return r; }
#endif
    char *r = sp_str_alloc(1); r[0] = '.'; r[1] = 0; return r;
  }
  while (s > path && SP_DIRNAME_SEP(s[-1])) s--;
#if defined(_WIN32)
  if (rn > 1 && (size_t)(s - path) < rn) SP_DIRNAME_ROOT();
#undef SP_DIRNAME_ROOT
#endif
  if (s == path) { char *r = sp_str_alloc(1); r[0] = '/'; r[1] = 0; return r; }
  size_t at = 0;
#if !defined(_WIN32)
  while (path[at] == '/' && path[at + 1] == '/') at++;   /* the separators a path starts with are one */
#endif
  size_t n = (size_t)(s - path) - at;
  char *buf = sp_str_alloc(n);
  memcpy(buf, path + at, n); buf[n] = 0;
  return buf;
}
/* File.dirname(path, level): the parent `level` times. The parent of "/" and
   of "." is itself, so the walk ends there however high the level is. */
const char *sp_file_dirname_level(const char *path, sp_int level) {
  if (level < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative level: %lld", (long long)level));
  SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (!level) {
    size_t start = 0;
#if !defined(_WIN32)
    while (path[start] == '/' && path[start + 1] == '/') start++;
#endif
    const char *r = !*path ? sp_str_dup(".") : start ? sp_str_from_bytes(path + start, strlen(path + start)) : sp_str_dup(path);
    return sp_path_part(r, sp_str_encoding_mode_of(path));
  }
  for (sp_int i = 0; i < level; i++) {
    const char *up = sp_file_dirname(path);
    if (!strcmp(up, path)) return up;
    path = up;
  }
  return path;
}
const char *sp_dir_pwd(void) {
  char *tmp = sp_file_getcwd();
  if (!tmp[0]) { free(tmp); return sp_str_empty; }
  size_t n = strlen(tmp);
  char *buf = sp_str_alloc(n);
  memcpy(buf, tmp, n + 1);
  free(tmp);
  if (sp_enc_default_ext_bin) sp_str_mark_binary(buf);
  return buf;
}
/* Dir.mkdir / Dir.rmdir / Dir.chdir: 0, or the Errno CRuby raises, under
   CRuby's labels; its block-form chdir says dir_chdir0 where this wrapper
   says chdir_path in both forms. A nil path (a NULL string at run time) is
   CRuby's TypeError, as it is for File.size and the time readers above. */
sp_int sp_dir_mkdir(const char *path) {
  return sp_dir_mkdir_mode(path, 0777);
}
/* Dir.mkdir(path, mode): the requested permissions, filtered by the
   process umask as the platform mkdir does. */
sp_int sp_dir_mkdir_mode(const char *path, sp_int mode) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (mkdir(path, (mode_t)mode) != 0) sp_file_raise_errno("dir_s_mkdir", path);
  return 0;
}
sp_int sp_dir_rmdir(const char *path) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (rmdir(path) != 0) sp_file_raise_errno("dir_s_rmdir", path);
  return 0;
}
sp_int sp_dir_chdir(const char *path) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (chdir(path) != 0) sp_file_raise_errno("chdir_path", path);
  return 0;
}
/* the block form: the same switch under CRuby's label for it */
sp_int sp_dir_chdir0(const char *path) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (chdir(path) != 0) sp_file_raise_errno("dir_chdir0", path);
  return 0;
}
const char *sp_dir_home(void) {
  char *h = sp_env_dup("HOME");
  if (!h) return sp_str_empty;
  const char *r = sp_str_dup_external(h);
  free(h);
  if (sp_enc_default_ext_bin) sp_str_mark_binary((char *)r);
  return r;
}
void sp_Dir_fin(void *p) { sp_Dir *d = (sp_Dir *)p; if (d->dp) { closedir(d->dp); d->dp = NULL; } }
void sp_Dir_scan(void *p) { sp_Dir *d = (sp_Dir *)p; if (d->path) sp_mark_string(d->path); }
/* Object#dup allocates an uninitialized Dir; it does not copy the stream. */
sp_Dir *sp_dir_dup_handle(sp_Dir *source) {
  (void)source;
  sp_Dir *copy = (sp_Dir *)sp_gc_alloc(sizeof(sp_Dir), sp_Dir_fin, sp_Dir_scan);
  copy->dp = NULL;
  copy->path = NULL;
  return copy;
}
sp_Dir *sp_Dir_new(const char *path) {SP_GC_ROOT_STR(path);
  DIR *dp = opendir(path ? path : "");
  if (!dp)
    sp_file_raise_errno("dir_initialize", path ? path : "");
  sp_Dir *d = (sp_Dir *)sp_gc_alloc(sizeof(sp_Dir), sp_Dir_fin, sp_Dir_scan);
  d->dp = dp;
  d->path = NULL;   /* set below: the sprintf may GC, and the scan reads path */
  SP_GC_ROOT(d);
  d->path = sp_str_retained(sp_sprintf("%s", path ? path : ""));
  sp_gc_wb((void *)d);   /* the sprintf can promote the rooted handle */
  return d;
}
/* Dir.for_fd(fd): take over a descriptor already opened on a directory. The
   handle owns the fd from here, as CRuby's does. */
sp_Dir *sp_Dir_for_fd(sp_int fd) {
  DIR *dp = fd >= 0 ? fdopendir((int)fd) : NULL;
  if (!dp) sp_raise_cls("Errno::EBADF", "Bad file descriptor - fdopendir");
  sp_Dir *d = (sp_Dir *)sp_gc_alloc(sizeof(sp_Dir), sp_Dir_fin, sp_Dir_scan);
  d->dp = dp;
  /* CRuby's Dir.for_fd has no path: the descriptor carries no name. */
  d->path = NULL;
  return d;
}
/* #entries / #children read the OPEN handle: a Dir from Dir.for_fd has no path
   to re-open, and re-opening by path would miss a directory that has since been
   renamed. Rewinds first so the listing is complete however far #read got. */
sp_StrArray *sp_Dir_entries_h(sp_Dir *d, sp_int children) {SP_GC_ROOT(d);
  SP_DIR_OPEN(d);
  rewinddir(d->dp);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  struct dirent *e;
  while ((e = readdir(d->dp)) != NULL) {
    if (children && (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)) continue;
    const char *name = sp_str_dup_external(e->d_name);
    if (sp_enc_default_ext_bin) sp_str_mark_binary((char *)name);
    sp_StrArray_push_e(a, sp_String_new_shared(name));
  }
  /* (the cursor stays at the end, as CRuby's Dir#entries and #children leave it: a read after answers nil) */
  return a;
}
sp_int sp_Dir_fchdir(sp_int fd) {
  if (fd < 0 || fchdir((int)fd) != 0)
    sp_raise_cls("Errno::EBADF", "Bad file descriptor - fchdir");
  return 0;
}
SP_NORETURN SP_COLD void sp_dir_raise_closed(void) {
  sp_raise_cls("IOError", "closed directory");
}
const char *sp_Dir_read(sp_Dir *d) {
  SP_GC_ROOT(d);
  SP_DIR_OPEN(d);
  struct dirent *e = readdir(d->dp);
  if (!e) return NULL;
  const char *r = sp_str_dup_external(e->d_name);
  if (sp_enc_default_ext_bin) sp_str_mark_binary((char *)r);
  return r;
}
/* NULL is Ruby nil in the string convention: a Dir from Dir.for_fd has no path,
   and CRuby answers nil for it rather than an empty string (#3365). */
const char *sp_Dir_path(sp_Dir *d) { return d ? d->path : NULL; }
/* Ruby Dir#path returns a fresh String; internal value-only readers use the
   raw getter above. A descriptor-created Dir still has a nil path. */
const char *sp_Dir_path_copy(sp_Dir *d) {
  SP_GC_ROOT(d);
  const char *path = sp_Dir_path(d);
  return path ? sp_str_dup(path) : NULL;
}
/* Object#to_s: #<Dir:0xADDR>; #inspect is the #<Dir:PATH> above. */
const char *sp_Dir_to_s(sp_Dir *d) {
  return d ? sp_sprintf("#<Dir:0x%016llx>", (unsigned long long)(uintptr_t)d) : SPL("");
}
/* Object#<=>: 0 for the same object, nil otherwise (a NULL handle is nil:
   0 against nil, nil against everything else); boxed, like sp_io_cmp. */
sp_RbVal sp_Dir_cmp(sp_Dir *d, sp_RbVal other) {
  if (other.tag == SP_TAG_NIL) return d ? sp_box_nil() : sp_box_int(0);
  if (other.tag == SP_TAG_OBJ && other.cls_id == SP_BUILTIN_DIR && (sp_Dir *)other.v.p == d)
    return sp_box_int(0);
  return sp_box_nil();
}
sp_RbVal sp_Dir_close(sp_Dir *d) { if (d && d->dp) { closedir(d->dp); d->dp = NULL; } return sp_box_nil(); }
sp_Dir *sp_Dir_rewind(sp_Dir *d) { SP_DIR_OPEN(d); rewinddir(d->dp); return d; }
sp_int sp_Dir_tell(sp_Dir *d) { SP_DIR_OPEN(d); return (sp_int)telldir(d->dp); }
sp_Dir *sp_Dir_seek(sp_Dir *d, sp_int pos) { SP_DIR_OPEN(d); seekdir(d->dp, (long)pos); return d; }
sp_int sp_Dir_fileno(sp_Dir *d) { SP_DIR_OPEN(d); return (sp_int)dirfd(d->dp); }
sp_StrArray *sp_dir_entries(const char *path) {SP_GC_ROOT_STR(path); return sp_dir_entries_impl(path, 0); }
sp_bool sp_dir_empty(const char *path) {SP_GC_ROOT_STR(path);
  struct stat st;
  if (!path || stat(path, &st) != 0) {
    if (path && errno == ENOTDIR) return FALSE;   /* a name below a file is no directory */
    sp_file_raise_errno("rb_dir_s_empty_p", path ? path : "");
  }
  if (!S_ISDIR(st.st_mode)) return FALSE;
  DIR *d = opendir(path);
  if (!d) return FALSE;
  struct dirent *e; sp_bool empty = TRUE;
  while ((e = readdir(d))) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    empty = FALSE; break;
  }
  closedir(d);
  return empty;
}
const char *sp_dir_home_user(const char *user) {SP_GC_ROOT_STR(user);
  if (!user || !*user) return sp_dir_home();
  struct passwd pw;
  char *buf = sp_userdb_user(user, &pw);
  if (!buf || !pw.pw_dir) {
    free(buf);
    sp_raise_cls("ArgumentError", sp_sprintf("user %s doesn't exist", user));
  }
  const char *home = sp_str_dup_external(pw.pw_dir);
  free(buf);
  return home;
}
sp_StrArray *sp_dir_children(const char *path) {SP_GC_ROOT_STR(path); return sp_dir_entries_impl(path, 1); }
/* Dir.entries / Dir.children with an encoding: keyword, the form Find.find
   lists a directory with. The name is checked first, as Encoding.find checks
   it (CRuby raises before it opens the directory), and nil keeps the
   default. A String tells only binary from text, so ASCII-8BIT marks the
   names binary and any other encoding leaves them as they are. */
sp_StrArray *sp_dir_entries_enc(const char *path, int children, sp_RbVal enc) {SP_GC_ROOT_STR(path);
  /* an encoding: is the names', whatever Encoding.default_external is */
  int binary = sp_enc_default_ext_bin;
  if (enc.tag != SP_TAG_NIL) {
    sp_RbVal e = sp_encoding_find(enc);
    binary = e.tag == SP_TAG_ENCODING && e.v.s && strcmp(e.v.s, "ASCII-8BIT") == 0;
  }
  return sp_dir_entries_bin(path, children, binary);
}

/* ---- Signal trap machinery + Enumerator cursor/generator ops moved from
   spinel_rt.h ----
   Only tiny TU-defined helpers are linked from here (the trap state, the
   proc argument/return slots; sp_proc_call and the boxed proc constructor
   are lib/sp_proc.c's): the heavy
   poly/hash/render helpers (sp_enum_items_from, sp_poly_each_elem, ...) stay
   `static` in the generated TU so -O1 still prunes them from programs that
   never use them -- de-externing those measurably bloats every test compile. */
#include <signal.h>
#include "sp_enum.h"
#include "sp_exc_ctx.h"
typedef struct sp_Proc sp_Proc;
extern char **environ;
extern sp_RbVal sp_box_proc(void *p);
extern const char *sp_trap_state[];
extern struct sp_Proc *sp_trap_proc[];
extern SP_NORETURN void sp_raise_stop_iteration(sp_RbVal result);
extern SP_TLS sp_RbVal _sp_proc_poly_ret;
extern SP_TLS sp_RbVal _sp_proc_kwnone;
extern SP_TLS sp_RbVal _sp_proc_poly_args[];
extern sp_int sp_proc_call(sp_Proc *p, sp_int argc, sp_int *args);
extern void sp_trap_call(sp_Proc *p, int no);
extern const char *sp_signal_signame(sp_int no);
extern SP_COLD int sp_signal_resolve(sp_RbVal sig);

sp_Enumerator *sp_Enumerator_dup(sp_Enumerator *e);
void sp_Enumerator_scan(void *p);
sp_Enumerator *sp_enum_with_src(sp_Enumerator *e, sp_RbVal src, const char *meth);
sp_Enumerator *sp_enum_as_gen(sp_Enumerator *e);
sp_RbVal sp_enum_with_index_value(sp_Enumerator *e);
sp_RbVal sp_enum_with_index_result(sp_Enumerator *e, sp_PolyArray *mapped);
sp_Enumerator *sp_Enumerator_new_from_items(sp_PolyArray *items);
sp_Enumerator *sp_Enumerator_with_index(sp_Enumerator *e, sp_int off);
sp_Enumerator *sp_Enumerator_new_gen(void (*gen)(sp_Fiber *), void *cap, sp_RbVal size);
void sp_range_nobeg_gen(sp_Fiber *f);   /* lib/sp_poly_cold.c */
sp_RbVal sp_enum_gen_pull(sp_Enumerator *e);
sp_RbVal sp_enum_next_item(sp_Enumerator *e);
sp_RbVal sp_enum_peek_item(sp_Enumerator *e);
sp_Enumerator *sp_Enumerator_rewind(sp_Enumerator *e);
sp_RbVal sp_enum_feed_value(sp_Enumerator *e, sp_RbVal v);
sp_PolyArray *sp_Enumerator_take(sp_Enumerator *e, sp_int n);
sp_PolyArray *sp_Enumerator_to_a(sp_Enumerator *e);
void sp_sig_c_handler(int no);
void sp_sig_thread_dispatch(void);   /* the generated TU (spinel_rt.h) */
int sp_exc_signal_of(const char *cls, const char *msg, void *ending);
void sp_exc_resignal(int no);
void sp_sig_exit_dispatch(void);
sp_RbVal sp_signal_trap(sp_RbVal sig, sp_RbVal handler);
sp_int sp_process_kill1(sp_RbVal sig, sp_int pid);
sp_RbVal sp_Enumerator_size(sp_Enumerator *e);

sp_Enumerator *sp_Enumerator_dup(sp_Enumerator *e) {SP_GC_ROOT(e);
  if (!e) return e;
  if (SP_UNLIKELY(e->str_tail)) return sp_enum_str_dup(e);
  sp_Enumerator *d = (sp_Enumerator *)sp_gc_alloc(sizeof(sp_Enumerator), NULL, sp_Enumerator_scan);
  *d = *e;
  return d;
}
/* A public copy of a generator walk that #next has started would share its
   fiber, so it raises as CRuby's does (until #rewind); one of a walk that has
   ended starts over */
sp_Enumerator *sp_Enumerator_clone(sp_Enumerator *e) {SP_GC_ROOT(e);
  /* (the walk of a chain that holds its sources answers the chain walked: the copy's, the copy) */
  if (e && e->is_chain && e->gen && !e->fib) {
    extern sp_Enumerator *sp_enum_chain_live(sp_RbVal sources);   /* lib/sp_poly_cold.c */
    sp_Enumerator *d = sp_enum_chain_live(e->source);
    d->frozen = e->frozen;
    return d;
  }
  /* Array walks use an index, Hash walks can store their generator in
     the tail. A successful last next is still suspended until the
     caller observes StopIteration. Copies always start without a feed. */
  if (e && e->str_tail && sp_enum_str(e)->has_ary) {
    sp_EnumStr *t = sp_enum_str(e);
    sp_Enumerator *run = t->ary_hash && t->ext ? t->ext : e;
    if (!run->gen_finished && (run->fib || run->cursor || run->peeked))
      sp_raise_cls("TypeError", "can't copy execution context");
    return sp_enum_ary_rewound(e);
  }
  if (!e) return e;
  if (e->gen && e->fib && !e->gen_finished) sp_raise_cls("TypeError", "can't copy execution context");
  sp_Enumerator *d = sp_Enumerator_dup(e);
  if (e->gen && e->fib) {
    d->fib = NULL; d->gen_finished = FALSE; d->peeked = FALSE; d->gen_result = sp_box_nil();
  }
  d->feed = sp_box_nil(); d->has_feed = FALSE;
  return d;
}
/* find(ifnone)'s Enumerator: a new one over what the receiver's each
   answered, from its start and with no size. The answered one may be an
   object the program holds, so it is left as it is. */
sp_Enumerator *sp_enum_sizeless_copy(sp_Enumerator *e, sp_RbVal ifnone) {SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(ifnone);
  if (!e) return e;
  sp_Enumerator *d = sp_Enumerator_dup(e);
  d->frozen = FALSE; d->size_nil = TRUE; d->cursor = 0; d->peeked = FALSE;
  d->fib = NULL; d->gen_finished = FALSE; d->fed_end = FALSE; d->gen_result = sp_box_nil();
  d->feed = sp_box_nil(); d->has_feed = FALSE;
  d->has_ifnone = TRUE; d->ifnone = ifnone;
  return d;
}
/* `x.to_enum(:m) { size }` of a builtin x: its blockless m's Enumerator, sized by what the block answers, asked each time.
   A copy from its start, for the same reason. */
sp_Enumerator *sp_enum_sized(sp_Enumerator *e, sp_RbVal block) {SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(block);
  if (!e) return e;
  sp_Enumerator *d = sp_Enumerator_dup(e);
  d->frozen = FALSE; d->cursor = 0; d->peeked = FALSE;
  d->fib = NULL; d->gen_finished = FALSE; d->fed_end = FALSE;
  if (!d->meth || strcmp(d->meth, "each_with_object") != 0) d->gen_result = sp_box_nil();   /* (that one's is its memo) */
  d->feed = sp_box_nil(); d->has_feed = FALSE;
  d->size_own = 3; d->size_nil = FALSE; d->gen_label = NULL; d->size = block;
  d->sized_of = e;
  return d;
}
sp_RbVal sp_poly_enum_sized(sp_RbVal e, sp_RbVal block) {
  if (e.tag != SP_TAG_OBJ || e.cls_id != SP_BUILTIN_ENUMERATOR || !e.v.p) return e;
  return sp_box_obj(sp_enum_sized((sp_Enumerator *)e.v.p, block), SP_BUILTIN_ENUMERATOR);
}
/* Public dup clears frozen state; internal walkers keep raw copies. */
sp_Enumerator *sp_Enumerator_dup_unfrozen(sp_Enumerator *e) {SP_GC_ROOT(e);
  /* an arithmetic sequence has no allocator in CRuby: its dup raises */
  if (e && e->is_aseq) sp_raise_cls("TypeError", "allocator undefined for Enumerator::ArithmeticSequence");
  sp_Enumerator *d = sp_Enumerator_clone(e);
  if (d) d->frozen = FALSE;
  return d;
}
void sp_PolyArray_pack_scan(void *p) {
  sp_PolyArray *a = (sp_PolyArray *)p;
  for (sp_int i = 0; i < a->len; i++) sp_mark_rbval(a->data[i]);
}
/* never pooled: a recycled pack would come back as an ordinary array still
   carrying the pack's scan function */
sp_PolyArray *sp_PolyArray_new_pack(void) {
  sp_PolyArray *a = (sp_PolyArray *)sp_gc_alloc(sizeof(sp_PolyArray), NULL, sp_PolyArray_pack_scan);
  a->data = a->inl; a->cap = SP_POLYARR_INLINE; a->len = 0;
  return a;
}
void sp_Enumerator_scan(void *p) {
  sp_Enumerator *e = (sp_Enumerator *)p;
  if (e->items) sp_gc_mark(e->items);
  if (e->fib) sp_gc_mark(e->fib);
  if (e->re_home) sp_gc_mark(e->re_home);
  if (e->gen_cap) sp_gc_mark(e->gen_cap);
  if (e->peeked) sp_mark_rbval(e->peek_val);
  if (e->is_bsearch) sp_mark_rbval(e->bsearch_result);
  if (e->bsearch_src) sp_gc_mark(e->bsearch_src);
  sp_mark_rbval(e->sub_pat);
  sp_mark_rbval(e->size);
  if (e->has_feed) sp_mark_rbval(e->feed);
  sp_mark_rbval(e->gen_result);
  sp_mark_rbval(e->source);
  sp_mark_string(e->meth);
  if (e->walk_buf) sp_gc_mark(e->walk_buf);
  if (e->walk_of) sp_gc_mark(e->walk_of);
  if (e->sized_of) sp_gc_mark(e->sized_of);
  if (e->insp_meth) { sp_mark_string(e->insp_meth); sp_mark_rbval(e->insp_src); sp_mark_rbval(e->insp_arg); }
  if (e->has_ifnone) sp_mark_rbval(e->ifnone);
}
sp_Enumerator *sp_enum_with_src(sp_Enumerator *e, sp_RbVal src, const char *meth) { sp_gc_wb((void*)e);
  e->source = src;
  e->has_src = TRUE;
  e->meth = meth;
  e->insp_meth = NULL;   /* (e may be named over the walk it was made from: it inspects as src's now) */
  /* a String Range, or a Range of the program's objects, counts no members
     without walking them (Range#size is nil for it), so the Enumerators it
     answers (step, %, each_slice) have no size either, though their members
     were materialized here */
  if (src.tag == SP_TAG_OBJ && (src.cls_id == SP_BUILTIN_STR_RANGE || src.cls_id == SP_BUILTIN_OBJ_RANGE)) e->size_nil = TRUE;
  /* nor does a String's each_line (CRuby counts no lines without walking
     them), with a separator or chomp: or not */
  if (meth && strncmp(meth, "each_line", 9) == 0) e->size_nil = TRUE;
  return e;
}
sp_Enumerator *sp_enum_as_gen(sp_Enumerator *e) {
  e->gen_label = TRUE;
  return e;
}
sp_Enumerator *sp_enum_set_insp(sp_Enumerator *e, sp_RbVal src, const char *meth, sp_int nargs, sp_RbVal arg) {
  sp_gc_wb((void *)e);
  e->insp_src = src;
  e->insp_arg = arg;
  e->insp_nargs = nargs;
  e->insp_meth = meth;
  return e;
}
/* e, which a blockless meth(arg) answered with arg made an Integer, inspects with arg as it was given (each_slice(2.7)) */
sp_Enumerator *sp_enum_given_arg(sp_Enumerator *e, const char *meth, sp_RbVal arg) {
  if (!e || (!e->insp_meth && e->source.tag == SP_TAG_NIL)) return e;
  return sp_enum_set_insp(e, e->insp_meth ? e->insp_src : e->source, meth, 1, arg);
}
/* e, which a blockless call on v's member Array answered, inspects as the call on v, with the arguments e shows */
sp_Enumerator *sp_enum_over(sp_Enumerator *e, sp_RbVal v) {
  if (!e) return e;
  if (e->insp_meth) { sp_gc_wb((void *)e); e->insp_src = v; return e; }
  const char *m = e->meth ? e->meth : SPL("each");
  if (strcmp(m, "each_with_object") == 0) return sp_enum_set_insp(e, v, m, 1, e->gen_result);   /* (its memo, as it is now) */
  return sp_enum_set_insp(e, v, m, 0, sp_box_nil());
}
/* Recognize the annotated materialized walks in the existing return
   dispatch; an inspect label must not turn a supported walk into an error. */
static void sp_io_codepoint_gen(sp_Fiber *f);
static int sp_enum_returns_source(sp_Enumerator *e) {
  if (e->gen == sp_io_codepoint_gen) return 1;
  const char *m = e->meth;
  return m && (strcmp(m, "each") == 0 || strcmp(m, "each_entry") == 0 || strcmp(m, "each_with_index") == 0 ||
               strncmp(m, "combination(", 12) == 0 ||
               strcmp(m, "permutation") == 0 || strncmp(m, "permutation(", 12) == 0 ||
               strncmp(m, "repeated_combination(", 21) == 0 ||
               strncmp(m, "repeated_permutation(", 21) == 0 ||
               /* Integer#times / #upto / #downto (and a String's #upto) */
               strcmp(m, "times") == 0 || strncmp(m, "upto(", 5) == 0 ||
               strncmp(m, "downto(", 7) == 0 ||
               /* a Hash's own walks, labeled only where the Hash is the source */
               strcmp(m, "each_pair") == 0 || strcmp(m, "each_key") == 0 ||
               strcmp(m, "each_value") == 0 ||
               /* a String's piece walks answer the String */
               strcmp(m, "each_char") == 0 || strcmp(m, "each_line") == 0 ||
               strcmp(m, "each_byte") == 0 || strcmp(m, "each_codepoint") == 0 ||
               /* each in reverse, by slices and by runs answers the receiver */
               strcmp(m, "reverse_each") == 0 || strncmp(m, "each_slice(", 11) == 0 ||
               strncmp(m, "each_cons(", 10) == 0);
}
/* cycle(n) walks its source n times and answers nil */
int sp_enum_returns_nil(sp_Enumerator *e) {
  return e->meth && strncmp(e->meth, "cycle(", 6) == 0;
}
sp_RbVal sp_enum_with_index_value(sp_Enumerator *e) {SP_GC_ROOT(e);
  if (sp_enum_returns_nil(e)) return sp_box_nil();
  if (sp_enum_returns_source(e))
    return sp_enum_source_answer(e);
  sp_raise_cls("NotImplementedError",
               sp_sprintf("Enumerator#with_index return value for a stored %s enumerator",
                          e->meth ? e->meth : "generator"));
  return sp_box_nil();
}
enum { SP_WHILE_TAKE, SP_WHILE_DROP, SP_WHILE_FIND, SP_WHILE_FIND_INDEX };
static int sp_enum_while_kind(const char *m) {
  return strcmp(m, "take_while") == 0 ? SP_WHILE_TAKE : strcmp(m, "drop_while") == 0 ? SP_WHILE_DROP :
         strcmp(m, "find") == 0 || strcmp(m, "detect") == 0 ? SP_WHILE_FIND : strcmp(m, "find_index") == 0 ? SP_WHILE_FIND_INDEX : -1;
}
static sp_Enumerator *sp_enum_named_src(sp_Enumerator *e);
static int sp_enum_gsub_pairs(sp_Enumerator *e);
int sp_enum_with_index_streams(sp_Enumerator *e) {
  if (sp_enum_hash_each(e)) return 1;
  if (e && sp_enum_ary_streams(e)) return 1;   /* (the block may change the Array) */
  if (!e || !e->gen || e->items || !e->meth) return 0;
  /* (a bsearch is steered by the block's answers too, an Array's through sp_enum_ary_bsearch) */
  if (strcmp(e->meth, "bsearch") == 0) return 1;
  /* (a take_while's, drop_while's or find's block says where the walk stops) */
  if (sp_enum_while_kind(e->meth) >= 0) return 1;
  if (sp_enum_named_src(e)) return 1;   /* (a map's, group_by's... keeps the answers itself) */
  if (sp_enum_gsub_pairs(e)) return 1;   /* (the block's answers are the replacements) */
  return e->gen != sp_enum_direct_generate && e->source.tag == SP_TAG_NIL && strcmp(e->meth, "each") == 0;
}
int sp_enum_with_index_gen_pull(sp_Enumerator *run, sp_Fiber **fiber, sp_int *cursor, sp_RbVal feed,
                            sp_RbVal *out, sp_RbVal *ret) {
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_RbVal v = sp_box_nil(); SP_GC_ROOT_RBVAL(v);
  sp_EnumRunStep step = sp_enum_run_pull(run, fiber, cursor, feed, &v);
  if (step == SP_ENUM_RUN_YIELD) { *out = v; return 1; }
  if (step == SP_ENUM_RUN_RETURN) *ret = v;
  else if (sp_enum_ary_streams(run)) *ret = sp_enum_source_answer(run);
  return 0;
}
sp_RbVal sp_enum_with_index_result(sp_Enumerator *e, sp_PolyArray *mapped) {SP_GC_ROOT(e);
  if (e->meth && (strcmp(e->meth, "map") == 0 || strcmp(e->meth, "collect") == 0))
    return sp_box_poly_array(mapped);
  /* (a sequence's source is not its receiver) */
  if (e->is_aseq) return sp_aseq_receiver(e);
  if (sp_enum_returns_nil(e)) return sp_box_nil();
  if (sp_enum_returns_source(e))
    return sp_enum_source_answer(e);
  sp_raise_cls("NotImplementedError",
               sp_sprintf("Enumerator#with_index return value for a stored %s enumerator",
                          e->meth ? e->meth : "generator"));
  return sp_box_nil();
}
/* `obj.then` / `obj.yield_self` with no block: an enumerator of exactly one
   element, the receiver, which is what CRuby answers (#4028). It renders as
   `#<Enumerator: 5:then>` and reports size 1. */
sp_Enumerator *sp_enum_of_one(sp_RbVal v, const char *meth) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, v);
  sp_Enumerator *e = sp_Enumerator_new_from_items(a);
  e->size = sp_box_int(1);
  return sp_enum_with_src(e, v, meth);
}
sp_Enumerator *sp_Enumerator_new_from_items(sp_PolyArray *items) {
  SP_GC_ROOT(items);
  sp_Enumerator *e = (sp_Enumerator *)sp_gc_alloc(sizeof(sp_Enumerator), NULL, sp_Enumerator_scan);
  e->items = items; e->cursor = 0; e->gen = NULL; e->gen_cap = NULL; e->fib = NULL; e->peeked = FALSE; e->size = sp_box_nil(); e->feed = sp_box_nil(); e->has_feed = FALSE; e->gen_result = sp_box_nil(); e->source = sp_box_nil(); e->meth = SPL("each");
  return e;
}
sp_Fiber *sp_Enumerator_new_fiber(sp_Enumerator *e) {
  if (!e || !e->gen) return NULL;
  SP_GC_ROOT(e);
  sp_Fiber *f = sp_Fiber_new(e->gen);
  /* its block reads and writes the `$~` of the frame it was made in, not a
     fiber's own: the registers of the fiber the Enumerator was made in,
     whichever fiber of that thread runs #next. Another thread's #next runs
     it in the registers of the fiber that resumes it: that thread's slot
     and the maker's would be one, which two workers switch at once. */
  f->re_shared = 2;
  f->walk = 1;   /* (sp_enum_gen_pull takes it back) */
  if (e->re_home && e->re_thread == sp_thread_cur_id()) {
    sp_gc_wb(f);
    f->re_owner = e->re_home;
  }
  if (e->gen_cap) {
    sp_gc_wb(f);
    f->user_data = e->gen_cap;
  }
  return f;
}
/* A direct run, like a suspended fiber, holds its last yield while the
   consumer handles it. */
static sp_EnumRunStep sp_enum_direct_pull(sp_EnumDirect *run, sp_RbVal feed, sp_RbVal *out) {
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_EnumRunStep step = run->pull(run, feed, out);
  sp_gc_wb(run);
  run->last = step == SP_ENUM_RUN_DONE ? sp_box_nil() : *out;
  return step;
}

void sp_enum_direct_generate(sp_Fiber *fiber) {
  sp_EnumDirect *capture = (sp_EnumDirect *)fiber->user_data;
  sp_EnumDirect *run = capture->fresh(capture);
  SP_GC_ROOT(run);
  sp_RbVal value = sp_box_nil(), feed = sp_box_nil();
  SP_GC_ROOT_RBVAL(value); SP_GC_ROOT_RBVAL(feed);
  sp_EnumRunStep step;
  while ((step = sp_enum_direct_pull(run, feed, &value)) == SP_ENUM_RUN_YIELD)
    feed = sp_Fiber_yield(value);
  sp_gc_wb(fiber);
  fiber->yielded_value = step == SP_ENUM_RUN_RETURN ? value : sp_box_nil();
}

sp_Enumerator *sp_Enumerator_new_direct(sp_EnumDirect *capture, sp_RbVal size) {
  SP_GC_ROOT(capture);
  return sp_Enumerator_new_gen(sp_enum_direct_generate, capture, size);
}

sp_Enumerator *sp_enum_fresh_direct_run(sp_Enumerator *source) {
  SP_GC_ROOT(source);
  sp_EnumDirect *capture = (sp_EnumDirect *)source->gen_cap;
  sp_EnumDirect *run = capture->fresh(capture);
  SP_GC_ROOT(run);
  run->running = TRUE;
  sp_Enumerator *walk = sp_Enumerator_dup(source);
  walk->gen_cap = run;
  walk->fib = NULL;
  walk->gen_finished = FALSE;
  walk->peeked = FALSE;
  walk->has_feed = FALSE;
  walk->gen_result = sp_box_nil();
  return walk;
}

sp_EnumRunStep sp_enum_run_resume(sp_Enumerator *source, sp_Fiber **fiber, sp_RbVal feed, sp_RbVal *out) {
  if (SP_UNLIKELY(sp_enum_poll_due())) sp_enum_pull_signal(source, fiber, feed);
  if (source->gen == sp_enum_direct_generate) {
    sp_EnumDirect *run = (sp_EnumDirect *)source->gen_cap;
    return sp_enum_direct_pull(run, feed, out);
  }
  if (!*fiber) *fiber = sp_Enumerator_new_fiber(source);
  if (!sp_Fiber_alive(*fiber)) return SP_ENUM_RUN_DONE;
  *out = sp_Fiber_resume(*fiber, feed);
  return sp_Fiber_alive(*fiber) ? SP_ENUM_RUN_YIELD : SP_ENUM_RUN_RETURN;
}
/* Each derived walk owns its cursor, its window and any fiber it needs to
   read its source. A direct source runs in the consumer's fiber. */
typedef struct {
  sp_EnumDirect direct;
  sp_Enumerator *source, *walk;
  sp_Fiber *fiber;
  sp_PolyArray *items;
  sp_RbVal memo;   /* each_with_object's object */
  sp_RbVal again;   /* has_again: the step the source's generator yielded once it rescued the block's StopIteration */
  sp_int cursor, arg, index, count;
  sp_bool cons, exhausted, has_again, live;   /* live: walk is a copy of an Array's Enumerator, read as it is walked */
} sp_EnumDerivedRun;

static void sp_enum_derived_scan(void *p) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)p;
  sp_mark_rbval(run->direct.last);
  sp_mark_rbval(run->memo);
  if (run->has_again) sp_mark_rbval(run->again);
  sp_gc_mark(run->source);
  if (run->walk) sp_gc_mark(run->walk);
  if (run->fiber) sp_gc_mark(run->fiber);
  if (run->items) sp_gc_mark(run->items);
}

sp_Enumerator *sp_enum_ary_fresh(sp_Enumerator *e);   /* sp_enum_str.c */
sp_bool sp_enum_ary_pull(sp_Enumerator *e, sp_bool peek, sp_RbVal *out);
static sp_EnumDirect *sp_enum_derived_fresh(sp_EnumDirect *direct) {
  sp_EnumDerivedRun *capture = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(capture);
  sp_Enumerator *live = sp_enum_ary_fresh(capture->source);
  sp_Enumerator *source = live ? live : sp_enum_prepare_run(sp_enum_walk(capture->source));
  SP_GC_ROOT(source);
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)sp_gc_alloc(sizeof *run, NULL, sp_enum_derived_scan);
  run->direct.fresh = direct->fresh;
  run->direct.pull = direct->pull;
  run->source = capture->source;
  run->walk = source;
  run->live = live != NULL;
  run->arg = capture->arg;
  run->cons = capture->cons;
  run->memo = capture->memo;
  return &run->direct;
}

static sp_EnumRunStep sp_enum_derived_pull(sp_EnumDerivedRun *run, sp_RbVal feed, sp_RbVal *out) {
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  if (run->has_again) { run->has_again = FALSE; *out = run->again; return SP_ENUM_RUN_YIELD; }
  if (run->live) return sp_enum_ary_pull(run->walk, FALSE, out) ? SP_ENUM_RUN_YIELD : SP_ENUM_RUN_DONE;
  if (run->walk->str_bytewise)   /* (a String's bytes, as they are now) */
    return sp_enum_str_byte_at(run->walk, run->cursor, out) ? (run->cursor++, SP_ENUM_RUN_YIELD) : SP_ENUM_RUN_DONE;
  if (!run->fiber && run->walk->gen && run->walk->gen != sp_enum_direct_generate) {
    sp_Fiber *fiber = sp_Enumerator_new_fiber(run->walk);
    sp_gc_wb(run);
    run->fiber = fiber;
  }
  return sp_enum_run_pull(run->walk, &run->fiber, &run->cursor, feed, out);
}

static void sp_enum_run_close_inner(sp_Enumerator *source, sp_Fiber *fiber) {
  SP_GC_ROOT(source);
  SP_GC_ROOT(fiber);
  if (fiber && fiber != sp_fiber_current && sp_Fiber_alive(fiber)) sp_Fiber_kill(fiber);
  if (source && source->gen == sp_enum_direct_generate && source->gen_cap) {
    sp_EnumDirect *direct = (sp_EnumDirect *)source->gen_cap;
    if (direct->fresh == sp_enum_derived_fresh) {
      sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
      sp_Fiber *inner = run->fiber;
      run->fiber = NULL;
      sp_enum_run_close_inner(run->walk, inner);
    }
  }
}

void sp_enum_run_close(sp_Enumerator *source, sp_Fiber *fiber) {
  SP_GC_ROOT(source);
  SP_GC_ROOT(fiber);
  if ((!fiber || !sp_Fiber_alive(fiber)) &&
      (!source || source->gen != sp_enum_direct_generate)) return;
  sp_unwind_state uw = sp_unwind_pause();
  SP_GC_ROOT_RBVAL(uw.value);
  sp_enum_run_close_inner(source, fiber);
  sp_unwind_restore(&uw);
}

sp_RbVal sp_enum_walk_result(sp_Enumerator *e);   /* sp_poly_cold.c */
/* Is e an Enumerator over an Array or a Hash that a with_index over it reads as it is walked? Not a with_index itself,
   whose steps' #feed goes to the walk it is over, nor bsearch_index's, whose answers turn the search */
sp_bool sp_enum_ary_read_live(sp_Enumerator *e) {
  if (!e || !e->str_tail || !sp_enum_str(e)->has_ary || sp_enum_str(e)->ary_kind == SP_ENUM_ARY_BSEARCH) return FALSE;
  return !(sp_enum_str(e)->ary_kind == SP_ENUM_ARY_PAIRS && e->source.tag == SP_TAG_OBJ && e->source.cls_id == SP_BUILTIN_ENUMERATOR);
}
static sp_EnumRunStep sp_enum_with_index_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_RbVal value;
  sp_EnumRunStep step = sp_enum_derived_pull(run, feed, &value);
  if (step != SP_ENUM_RUN_YIELD) {
    /* (an arithmetic sequence's each answers the sequence, its with_index
       the step's receiver) */
    if (step == SP_ENUM_RUN_RETURN) *out = run->walk && run->walk->is_aseq ? sp_aseq_receiver(run->walk) : value;
    else if (sp_enum_ary_read_live(run->source)) { *out = sp_enum_walk_result(run->source); return SP_ENUM_RUN_RETURN; }
    return step;
  }
  SP_GC_ROOT_RBVAL(value);
  sp_PolyArray *pair = sp_PolyArray_new();
  SP_GC_ROOT(pair);
  sp_PolyArray_push(pair, sp_enum_step_item(run->walk->yields_pair, value));
  sp_PolyArray_push(pair, sp_box_int(run->arg + run->index++));
  *out = sp_box_poly_array(pair);
  return SP_ENUM_RUN_YIELD;
}

/* Is e a with_index or each_with_index of a blockless gsub's or gsub!'s Enumerator, or one of such a one? */
static int sp_enum_gsub_pairs(sp_Enumerator *e) {
  int pairs = 0;
  for (; e && e->gen == sp_enum_direct_generate && ((sp_EnumDirect *)e->gen_cap)->pull == sp_enum_with_index_pull; pairs = 1)
    e = ((sp_EnumDerivedRun *)e->gen_cap)->source;
  return pairs && e && e->meth && !strncmp(e->meth, "gsub", 4);
}

static sp_PolyArray *sp_enum_derived_items(sp_EnumDerivedRun *run) {
  if (!run->items) {
    sp_PolyArray *items = sp_PolyArray_new();
    sp_gc_wb(run);
    run->items = items;
  }
  return run->items;
}

static sp_EnumRunStep sp_enum_cycle_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run);
  sp_PolyArray *seen = sp_enum_derived_items(run);
  /* (cons: a counted cycle, arg its passes left) */
  if (!run->exhausted && !(run->cons && run->arg <= 0)) {
    if (sp_enum_derived_pull(run, sp_box_nil(), out) == SP_ENUM_RUN_YIELD) {
      sp_PolyArray_push(seen, *out);
      return SP_ENUM_RUN_YIELD;
    }
    run->exhausted = TRUE;
    run->arg--;
  }
  if (!seen->len || (run->cons && run->arg <= 0)) {
    *out = sp_box_nil();
    return SP_ENUM_RUN_RETURN;
  }
  *out = seen->data[run->index];
  run->index = (run->index + 1) % seen->len;
  if (run->cons && run->index == 0) run->arg--;
  return SP_ENUM_RUN_YIELD;
}

/* A blockless permutation, combination or a repeated form over an Array: the elements are read when a walk starts, as
   CRuby copies them there (tuples of one read the Array itself), and the tuples made one at a time, in the order of
   their indexes */
enum { SP_CMB_PERM, SP_CMB_COMB, SP_CMB_RPERM, SP_CMB_RCOMB };
static const char *const sp_cmb_names[] = { "permutation", "combination", "repeated_permutation", "repeated_combination" };
typedef struct {
  sp_EnumDirect direct;
  sp_RbVal ary, snap;   /* snap: the elements this walk reads */
  sp_IntArray *at;      /* the indexes of the tuple the walk is at */
  sp_int k;
  sp_bool full, over;   /* full: a permutation with no count, of the whole Array */
  unsigned char kind;
} sp_AryCmbRun;
sp_int sp_enum_ary_len(sp_RbVal a);
sp_RbVal sp_enum_ary_at(sp_RbVal a, sp_int i);
sp_PolyArray *sp_enum_items_from(sp_RbVal v);
sp_bool sp_enum_hash_recv(sp_RbVal v);
sp_Bigint *sp_bigint_pow(sp_Bigint *base, int64_t exp);
static void sp_ary_cmb_scan(void *p) {
  sp_AryCmbRun *run = (sp_AryCmbRun *)p;
  sp_mark_rbval(run->direct.last); sp_mark_rbval(run->ary); sp_mark_rbval(run->snap);
  if (run->at) sp_gc_mark(run->at);
}
static sp_EnumRunStep sp_ary_cmb_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out);
static sp_EnumDirect *sp_ary_cmb_fresh(sp_EnumDirect *direct);
static sp_AryCmbRun *sp_ary_cmb_run(sp_RbVal ary, sp_int k, int kind, sp_bool full) {
  SP_GC_ROOT_RBVAL(ary);
  sp_AryCmbRun *run = (sp_AryCmbRun *)sp_gc_alloc(sizeof *run, NULL, sp_ary_cmb_scan);
  run->direct.fresh = sp_ary_cmb_fresh;
  run->direct.pull = sp_ary_cmb_pull;
  run->direct.last = sp_box_nil();
  run->ary = ary; run->snap = sp_box_nil(); run->k = k; run->full = full; run->kind = (unsigned char)kind;
  return run;
}
static sp_EnumDirect *sp_ary_cmb_fresh(sp_EnumDirect *direct) {
  sp_AryCmbRun *source = (sp_AryCmbRun *)direct;
  return &sp_ary_cmb_run(source->ary, source->k, source->kind, source->full)->direct;
}
/* The least index from i up that the first j of the tuple do not hold, or len */
static sp_int sp_ary_cmb_free(const sp_IntArray *at, sp_int j, sp_int i, sp_int len) {
  const sp_int *d = at->data + at->start;
  for (; i < len; i++) {
    sp_int q = 0;
    while (q < j && d[q] != i) q++;
    if (q == j) break;
  }
  return i;
}
/* Move to the next tuple's indexes: the last one that can grow does, and those after it start over */
static sp_bool sp_ary_cmb_next(sp_AryCmbRun *run, sp_int len) {
  sp_IntArray *at = run->at;
  sp_int k = at->len, *d = at->data + at->start;
  for (sp_int j = k - 1; j >= 0; j--) {
    sp_int i = d[j] + 1;
    if (run->kind == SP_CMB_PERM) i = sp_ary_cmb_free(at, j, i, len);
    if (i >= (run->kind == SP_CMB_COMB ? len - (k - 1 - j) : len)) continue;
    d[j] = i;
    for (sp_int q = j + 1; q < k; q++)
      d[q] = run->kind == SP_CMB_PERM ? sp_ary_cmb_free(at, q, 0, len) :
             run->kind == SP_CMB_COMB ? d[q - 1] + 1 : run->kind == SP_CMB_RCOMB ? i : 0;
    return TRUE;
  }
  return FALSE;
}
static sp_EnumRunStep sp_ary_cmb_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_AryCmbRun *run = (sp_AryCmbRun *)direct;
  SP_GC_ROOT(run);
  sp_int len;
  if (run->over) goto over;
  if (!run->at) {
    len = sp_enum_ary_len(run->ary);
    sp_int k = run->full ? len : run->k;
    if (k < 0 || (k > len && (run->kind == SP_CMB_PERM || run->kind == SP_CMB_COMB)) || (k > 0 && len == 0)) goto over;
    sp_RbVal ary = sp_arr_res(run->ary);   /* (an Array moved to other storage is read there) */
    sp_bool ints = ary.cls_id == SP_BUILTIN_INT_ARRAY;
    sp_RbVal snap = k <= 1 ? run->ary : ints ? sp_box_int_array(sp_IntArray_dup((sp_IntArray *)ary.v.p))
                         : sp_box_poly_array(sp_enum_items_from(run->ary));
    sp_gc_wb(run);
    run->snap = snap;
    sp_IntArray *at = sp_IntArray_new();
    sp_gc_wb(run);
    run->at = at;
    for (sp_int i = 0; i < k; i++) sp_IntArray_push(at, run->kind == SP_CMB_PERM || run->kind == SP_CMB_COMB ? i : 0);
  }
  else {
    len = sp_enum_ary_len(run->snap);
    if (!sp_ary_cmb_next(run, len)) goto over;
  }
  sp_int k = run->at->len;
  sp_RbVal snap = sp_arr_res(run->snap);
  if (snap.cls_id == SP_BUILTIN_INT_ARRAY) {
    sp_IntArray *t = sp_IntArray_new(); SP_GC_ROOT(t);
    sp_IntArray *s = (sp_IntArray *)snap.v.p;
    for (sp_int i = 0; i < k; i++) sp_IntArray_push_o(t, sp_IntArray_oget(s, run->at->data[run->at->start + i]));
    *out = sp_box_int_array(t);
  }
  else {
    sp_PolyArray *t = sp_PolyArray_new(); SP_GC_ROOT(t);
    for (sp_int i = 0; i < k; i++) sp_PolyArray_push(t, sp_enum_ary_at(run->snap, run->at->data[run->at->start + i]));
    *out = sp_box_poly_array(t);
  }
  return SP_ENUM_RUN_YIELD;
over:
  run->over = TRUE;
  *out = run->ary;
  return SP_ENUM_RUN_RETURN;
}
sp_Enumerator *sp_enum_ary_combinator(sp_RbVal ary, sp_int k, int kind, sp_bool full) {
  if (ary.tag == SP_TAG_NIL || !ary.v.p) sp_nil_recv(sp_cmb_names[kind]);
  SP_GC_ROOT_RBVAL(ary);
  sp_AryCmbRun *run = sp_ary_cmb_run(ary, k, kind, full);
  SP_GC_ROOT(run);
  sp_Enumerator *e = sp_Enumerator_new_direct(&run->direct, sp_box_nil());
  SP_GC_ROOT(e);
  return sp_enum_with_src(e, ary, full ? SPL("permutation") : sp_sprintf("%s(%lld)", sp_cmb_names[kind], (long long)k));
}
/* v * m, or that over d where d divides it, past the word as a Bignum */
static sp_RbVal sp_ary_cmb_mul(sp_RbVal v, sp_int m, sp_int d) {
  sp_int z;
  if (v.tag == SP_TAG_INT && !__builtin_mul_overflow(v.v.i, m, &z)) return sp_box_int(z / d);
  SP_GC_ROOT_RBVAL(v);
  sp_Bigint *b = v.tag == SP_TAG_INT ? sp_bigint_new_int(v.v.i) : (sp_Bigint *)v.v.p; SP_GC_ROOT(b);
  b = sp_bigint_mul(b, sp_bigint_new_int(m));
  if (d != 1) b = sp_bigint_div(b, sp_bigint_new_int(d));
  if (sp_bigint_bit_length(b) < (intptr_t)(sizeof(sp_int) * 8 - 1)) return sp_box_int((sp_int)sp_bigint_to_int(b));
  return sp_box_bigint(b);
}
/* How many tuples there are, from the Array's length now */
static sp_RbVal sp_ary_cmb_size(sp_Enumerator *e) {
  const sp_AryCmbRun *run = (const sp_AryCmbRun *)e->gen_cap;
  sp_int n = sp_enum_ary_len(run->ary), k = run->full ? n : run->k;
  sp_RbVal v = sp_box_int(1);
  SP_GC_ROOT_RBVAL(v);
  if (k < 0) return sp_box_int(0);
  if (k == 0) return v;
  if (run->kind == SP_CMB_RPERM) {
    if (n <= 1) return sp_box_int(n);
    sp_int z = 1, i = 0;
    while (i < k && !__builtin_mul_overflow(z, n, &z)) i++;
    return i == k ? sp_box_int(z) : sp_box_bigint(sp_bigint_pow(sp_bigint_new_int(n), k));
  }
  if (run->kind == SP_CMB_PERM) {
    if (k > n) return sp_box_int(0);
    for (sp_int i = 0; i < k; i++) v = sp_ary_cmb_mul(v, n - i, 1);
    return v;
  }
  if (n == 0) return sp_box_int(0);
  if (run->kind == SP_CMB_RCOMB) {
    sp_int m;
    if (__builtin_add_overflow(n, k - 1, &m)) {   /* (k + 1) ... (k + n - 1) over (n - 1)!, whose factors pass the word */
      sp_Bigint *b = sp_bigint_new_int(1); SP_GC_ROOT(b);
      sp_Bigint *f = sp_bigint_new_int(k); SP_GC_ROOT(f);
      sp_Bigint *one = sp_bigint_new_int(1); SP_GC_ROOT(one);
      for (sp_int i = 1; i < n; i++) {
        f = sp_bigint_add(f, one);
        b = sp_bigint_mul(b, f);
        b = sp_bigint_div(b, sp_bigint_new_int(i));
      }
      return sp_ary_cmb_mul(sp_box_bigint(b), 1, 1);
    }
    n = m;
  }
  if (k > n - k) k = n - k;
  if (k < 0) return sp_box_int(0);
  for (sp_int i = 0; i < k; i++) v = sp_ary_cmb_mul(v, n - i, i + 1);
  return v;
}

static sp_EnumRunStep sp_enum_regroup_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_PolyArray *items = run->items;
  if (!run->exhausted) {
    items = sp_enum_derived_items(run);
    sp_RbVal value, step_feed = feed;
    SP_GC_ROOT_RBVAL(step_feed);
    while (items->len < run->arg && sp_enum_derived_pull(run, step_feed, &value) == SP_ENUM_RUN_YIELD) {
      step_feed = sp_box_nil();
      sp_PolyArray_push(items, sp_enum_step_item(run->walk->yields_pair, value));
    }
    run->exhausted = items->len < run->arg;
  }
  if (!items || !items->len || (run->cons && run->exhausted)) {
    *out = run->memo.tag != SP_TAG_NIL ? run->memo : sp_box_obj(run->source, SP_BUILTIN_ENUMERATOR);
    return SP_ENUM_RUN_RETURN;
  }
  if (run->cons) {
    sp_PolyArray *window = sp_PolyArray_new_cap(items->len);
    for (sp_int i = 0; i < items->len; i++) sp_PolyArray_push(window, items->data[i]);
    memmove(items->data, items->data + 1, (size_t)(--items->len) * sizeof(sp_RbVal));
    *out = sp_box_poly_array(window);
  } else {
    run->items = NULL;
    *out = sp_box_poly_array(items);
  }
  return SP_ENUM_RUN_YIELD;
}

static sp_Enumerator *sp_enum_derived(sp_Enumerator *e, sp_EnumRunStep (*pull)(sp_EnumDirect *, sp_RbVal, sp_RbVal *),
                                     sp_int arg, sp_bool cons, sp_RbVal size) {
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(size);
  sp_EnumDerivedRun *capture = (sp_EnumDerivedRun *)sp_gc_alloc(sizeof *capture, NULL, sp_enum_derived_scan);
  capture->direct.fresh = sp_enum_derived_fresh;
  capture->direct.pull = pull;
  capture->source = e;
  capture->arg = arg;
  capture->cons = cons;
  capture->memo = sp_box_nil();
  sp_Enumerator *r = sp_Enumerator_new_direct(&capture->direct, sp_box_nil());
  r->size = size;   /* (e's own, which a size Proc may have answered: Enumerator.new's conversion is done) */
  r->source = e->source;
  sp_enum_inherit_size(r, e);
  if (r->size_own) { r->size_own = 0; r->size = sp_box_nil(); }   /* (asked of e when it is: sp_enum_derived_size) */
  return r;
}

sp_Enumerator *sp_Enumerator_cycle_gen(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_Enumerator *r = sp_enum_derived(e, sp_enum_cycle_pull, 0, FALSE, sp_box_nil());
  if (e) sp_enum_set_insp(r, sp_box_obj(e, SP_BUILTIN_ENUMERATOR), SPL("cycle"), 0, sp_box_nil());
  return r;
}

/* ...n times over */
sp_Enumerator *sp_Enumerator_cycle_gen_n(sp_Enumerator *e, sp_int n) {
  SP_GC_ROOT(e);
  sp_Enumerator *r = sp_enum_derived(e, sp_enum_cycle_pull, n, TRUE, sp_box_nil());
  if (e) sp_enum_set_insp(r, sp_box_obj(e, SP_BUILTIN_ENUMERATOR), SPL("cycle"), 1, sp_box_int(n));
  return r;
}
/* A blockless cycle or cycle(n) over an Array: the Array is read as it is walked, each round as long as it is by then */
typedef struct {
  sp_EnumDirect direct;
  sp_RbVal ary;
  sp_int rounds, left, i;
  sp_bool endless;   /* no count: left is 1 until the Array has nothing to repeat */
} sp_AryCycleRun;
sp_int sp_enum_ary_len(sp_RbVal a);
sp_RbVal sp_enum_ary_at(sp_RbVal a, sp_int i);
static void sp_ary_cycle_scan(void *p) {
  sp_AryCycleRun *run = (sp_AryCycleRun *)p;
  sp_mark_rbval(run->direct.last); sp_mark_rbval(run->ary);
}
static sp_AryCycleRun *sp_ary_cycle_run(sp_RbVal ary, sp_int n, sp_bool endless);
static sp_EnumDirect *sp_ary_cycle_fresh(sp_EnumDirect *direct) {
  sp_AryCycleRun *source = (sp_AryCycleRun *)direct;
  /* (a Hash's rounds repeat the pairs it has where the first starts) */
  if (sp_enum_hash_recv(source->ary)) {
    SP_GC_ROOT(source);
    return &sp_ary_cycle_run(sp_box_poly_array(sp_enum_items_from(source->ary)), source->rounds, source->endless)->direct;
  }
  return &sp_ary_cycle_run(source->ary, source->rounds, source->endless)->direct;
}
static sp_EnumRunStep sp_ary_cycle_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_AryCycleRun *run = (sp_AryCycleRun *)direct;
  sp_int len = sp_enum_ary_len(run->ary);
  if (run->i > 0 && run->i >= len) {   /* the round is over */
    run->i = 0;
    if (!run->endless) run->left--;
  }
  if (len <= 0 || run->left <= 0) { run->left = 0; *out = sp_box_nil(); return SP_ENUM_RUN_RETURN; }
  *out = sp_enum_ary_at(run->ary, run->i++);
  return SP_ENUM_RUN_YIELD;
}
static sp_AryCycleRun *sp_ary_cycle_run(sp_RbVal ary, sp_int n, sp_bool endless) {
  SP_GC_ROOT_RBVAL(ary);
  sp_AryCycleRun *run = (sp_AryCycleRun *)sp_gc_alloc(sizeof *run, NULL, sp_ary_cycle_scan);
  run->direct.fresh = sp_ary_cycle_fresh;
  run->direct.pull = sp_ary_cycle_pull;
  run->direct.last = sp_box_nil();
  run->ary = ary; run->rounds = run->left = n; run->endless = endless;
  return run;
}
sp_Enumerator *sp_enum_ary_cycle(sp_RbVal ary, sp_int n, sp_bool endless) {
  SP_GC_ROOT_RBVAL(ary);
  sp_AryCycleRun *run = sp_ary_cycle_run(ary, endless ? 1 : n, endless);
  SP_GC_ROOT(run);
  sp_Enumerator *e = sp_Enumerator_new_direct(&run->direct, sp_box_nil());
  SP_GC_ROOT(e);
  return sp_enum_with_src(e, ary, endless ? SPL("cycle") : sp_sprintf("cycle(%lld)", (long long)n));
}
/* its size, from the Array's length now */
static sp_RbVal sp_ary_cycle_size(sp_Enumerator *e) {
  const sp_AryCycleRun *run = (const sp_AryCycleRun *)e->gen_cap;
  sp_int len = sp_enum_ary_len(run->ary), n = run->rounds, z;
  if (len <= 0 || n <= 0) return sp_box_int(0);
  if (run->endless) return sp_box_float(INFINITY);
  if (!__builtin_mul_overflow(len, n, &z)) return sp_box_int(z);
  sp_Bigint *b = sp_bigint_new_int(len); SP_GC_ROOT(b);
  sp_Bigint *m = sp_bigint_new_int(n);
  return sp_box_bigint(sp_bigint_mul(b, m));
}

int sp_enum_collector_number(const char *meth);   /* sp_poly_cold.c */
sp_RbVal sp_enum_collected(int op, sp_PolyArray *items, sp_RbVal memo);
sp_RbVal sp_enum_collect_memo(int op);
void sp_enum_collect_answer(int op, sp_PolyArray *items, sp_RbVal memo, sp_RbVal v, sp_Enumerator *source, sp_Fiber *fiber);
/* A blockless map, group_by... over an Enumerator: the source's own steps. Each element is kept with the block's answer
   to it (index 1 while one waits for it), and the last step answers what the method makes of them (arg, its number);
   each_entry's, which collects nothing, yields each step as one item and answers the source. The source's own
   yield is answered nil, as the method's block answers it: the fed value is the method's. */
static sp_EnumRunStep sp_enum_named_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  if (run->arg >= 0) {
    sp_PolyArray *items = sp_enum_derived_items(run);
    if (run->memo.tag == SP_TAG_NIL) {
      sp_RbVal memo = sp_enum_collect_memo((int)run->arg);
      sp_gc_wb(run);
      run->memo = memo;
    }
    if (run->index == 1) {
      run->index = 0;
      sp_enum_collect_answer((int)run->arg, items, run->memo, feed, run->walk, run->fiber);
    }
    sp_EnumRunStep step = sp_enum_derived_pull(run, sp_box_nil(), out);
    if (step == SP_ENUM_RUN_YIELD) {
      sp_RbVal value = *out; SP_GC_ROOT_RBVAL(value);
      sp_PolyArray_push(items, sp_enum_step_item(run->walk->yields_pair, value));
      run->index = 1;
      return step;
    }
    *out = sp_enum_collected((int)run->arg, items, run->memo);
    return SP_ENUM_RUN_RETURN;
  }
  sp_EnumRunStep step = sp_enum_derived_pull(run, sp_box_nil(), out);
  if (step == SP_ENUM_RUN_YIELD) {
    *out = sp_enum_step_item(run->walk->yields_pair, *out);
    return step;
  }
  *out = sp_box_obj(run->source, SP_BUILTIN_ENUMERATOR);
  return SP_ENUM_RUN_RETURN;
}
/* A blockless take_while, drop_while, find or find_index (arg, SP_WHILE_*) over an Enumerator: the block's answer to each
   element says whether the walk goes on. The kept elements, the one found or its index is the value. index is 1 while an
   element waits for its answer and 2 once the walk is over; exhausted, that drop_while keeps what is left. */
static sp_EnumRunStep sp_enum_while_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_bool drop = run->arg == SP_WHILE_DROP, find = run->arg == SP_WHILE_FIND || run->arg == SP_WHILE_FIND_INDEX;
  sp_PolyArray *kept = sp_enum_derived_items(run);
  sp_RbVal value = sp_box_nil(); SP_GC_ROOT_RBVAL(value);
  if (run->index == 1) {
    sp_bool yes = feed.tag != SP_TAG_NIL && !(feed.tag == SP_TAG_BOOL && !feed.v.b);
    run->index = 0;
    if (drop && !yes) run->exhausted = TRUE;
    if (find ? yes : drop ? run->exhausted : yes)
      sp_PolyArray_push(kept, run->arg == SP_WHILE_FIND_INDEX ? sp_box_int(run->count) : run->direct.last);
    run->count++;
    if (find ? yes : !drop && !yes) {   /* the source's ensure runs here */
      sp_Fiber *fiber = run->fiber;
      run->index = 2;
      sp_enum_run_close(run->walk, fiber);
    }
  }
  while (run->index != 2) {
    if (sp_enum_derived_pull(run, sp_box_nil(), &value) != SP_ENUM_RUN_YIELD) { run->index = 2; break; }
    if (run->exhausted) { sp_PolyArray_push(kept, value); continue; }
    run->index = 1;
    *out = value;
    return SP_ENUM_RUN_YIELD;
  }
  *out = !find ? sp_box_poly_array(kept) : kept->len ? kept->data[0] : sp_box_nil();
  return SP_ENUM_RUN_RETURN;
}
sp_Enumerator *sp_enum_reenum_named(sp_Enumerator *e, const char *meth) {
  SP_GC_ROOT(e);
  if (!e) return e;
  int kind = sp_enum_while_kind(meth);
  sp_Enumerator *w = sp_enum_derived(e, kind >= 0 ? sp_enum_while_pull : sp_enum_named_pull,
                                     kind >= 0 ? kind : sp_enum_collector_number(meth), FALSE, sp_box_nil());
  w->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR); w->has_src = TRUE; w->meth = meth;
  w->yields_pair = kind < 0 && sp_enum_collector_number(meth) < 0 ? 0 : e->yields_pair;   /* (each_entry packs its steps) */
  return w;
}
/* (its size is the source's, asked for when it is) */
static sp_Enumerator *sp_enum_named_src(sp_Enumerator *e) {
  if (e->gen != sp_enum_direct_generate || !e->gen_cap) return NULL;
  sp_EnumDirect *direct = (sp_EnumDirect *)e->gen_cap;
  return direct->pull == sp_enum_named_pull ? ((sp_EnumDerivedRun *)direct)->source : NULL;
}

/* the source of a blockless map, select or the like, whose steps are the source's own; each_entry packs them */
sp_Enumerator *sp_enum_collector_src(sp_Enumerator *e) {
  sp_Enumerator *src = sp_enum_named_src(e);
  return src && ((sp_EnumDerivedRun *)e->gen_cap)->arg >= 0 ? src : NULL;
}
int sp_enum_is_named(const sp_Enumerator *e);
int sp_enum_is_named(const sp_Enumerator *e) { return sp_enum_named_src((sp_Enumerator *)e) != NULL; }

/* each_entry's step: the item the source yields, several values a step
   packed into one Array, as CRuby's each_entry yields them */
static sp_EnumRunStep sp_enum_entries_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_RbVal value;
  sp_EnumRunStep step = sp_enum_derived_pull(run, feed, &value);
  if (step != SP_ENUM_RUN_YIELD) {
    if (step == SP_ENUM_RUN_RETURN) *out = value;
    return step;
  }
  *out = sp_enum_step_item(run->walk->yields_pair, value);
  return SP_ENUM_RUN_YIELD;
}

/* Blockless each_entry on a generator or endless Enumerator: its items as
   they are pulled, so e.each_entry.first runs the generator only to its
   first yield */
sp_Enumerator *sp_Enumerator_entries_gen(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_Enumerator *r = sp_enum_derived(e, sp_enum_entries_pull, 0, FALSE, e ? e->size : sp_box_nil());
  sp_gc_wb(r);
  if (e) r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
  r->meth = SPL("each_entry");
  if (e) sp_enum_set_insp(r, r->source, r->meth, 0, sp_box_nil());
  return r;
}

/* each_with_object's step: the item the source yields (several values a
   step packed into one Array) and the object, two values; its walk answers
   the object */
static sp_EnumRunStep sp_enum_with_object_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_EnumDerivedRun *run = (sp_EnumDerivedRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_RbVal value;
  sp_EnumRunStep step = sp_enum_derived_pull(run, feed, &value);
  if (step != SP_ENUM_RUN_YIELD) {
    if (step == SP_ENUM_RUN_RETURN) *out = run->memo;
    return step;
  }
  SP_GC_ROOT_RBVAL(value);
  sp_PolyArray *pair = sp_PolyArray_new();
  SP_GC_ROOT(pair);
  sp_PolyArray_push(pair, sp_enum_step_item(run->walk->yields_pair, value));
  sp_PolyArray_push(pair, run->memo);
  *out = sp_box_poly_array(pair);
  return SP_ENUM_RUN_YIELD;
}

/* Blockless each_with_object(memo) on a generator or endless Enumerator:
   the pairs as they are pulled, labeled as sp_enum_pairs_ewo labels the
   materialized one */
sp_Enumerator *sp_Enumerator_with_object_gen(sp_Enumerator *e, sp_RbVal memo) {
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(memo);
  sp_Enumerator *r = sp_enum_derived(e, sp_enum_with_object_pull, 0, FALSE, e ? e->size : sp_box_nil());
  SP_GC_ROOT(r);
  sp_EnumDerivedRun *capture = (sp_EnumDerivedRun *)r->gen_cap;
  sp_gc_wb(capture);
  capture->memo = memo;
  sp_gc_wb(r);
  r->yields_pair = SP_PAIR_EACH;
  if (e) { r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR); r->has_src = TRUE; }
  r->meth = SPL("each_with_object");
  r->gen_result = memo;
  return r;
}

static sp_RbVal sp_enum_count_box(sp_Bigint *b) {
  return sp_bigint_bit_length(b) < (intptr_t)(sizeof(sp_int) * 8 - 1) ? sp_box_int((sp_int)sp_bigint_to_int(b)) : sp_box_bigint(b);
}
/* A Float with no fraction as an Integer: a Bignum past the word alone, which a build without Bignums refuses */
static sp_RbVal sp_enum_float_count(sp_float f) {
  sp_float lim = (sp_float)((uint64_t)1 << (sizeof(sp_int) * 8 - 1));
  return f >= -lim && f < lim ? sp_box_int((sp_int)f) : sp_enum_count_box(sp_bigint_new_double(f));
}
sp_RbVal sp_enum_window_count_num(sp_RbVal z, sp_int n, sp_bool cons);   /* sp_poly_cold.c */
sp_RbVal sp_enum_size_rat_int(sp_RbVal size);   /* sp_poly_cold.c */
/* The windows of n over a source of size z, as CRuby counts them: (z + n - 1).div(n) slices, or z - n + 1 runs, none
   where that is negative. nil and an infinite count of slices stay as they are. */
sp_RbVal sp_enum_window_count(sp_RbVal z, sp_int n, sp_bool cons) {
  if (z.tag == SP_TAG_FLT) {
    sp_float f = z.v.f;
    if (cons && f != f) sp_raise_cls("ArgumentError", "comparison of Float with 0 failed");
    if (cons) { f += (sp_float)(1 - n); return f < 0 ? sp_box_int(0) : sp_box_float(f); }
    if (f != f) sp_raise_cls("FloatDomainError", "NaN");
    if (f - f != 0) return z;
    return sp_enum_float_count(__builtin_floor((f + (sp_float)(n - 1)) / (sp_float)n));
  }
  if (z.tag == SP_TAG_INT) {
    sp_int len = z.v.i;
    return sp_box_int(cons ? (len >= n ? len - n + 1 : 0) : len / n + (len % n > 0));
  }
  if (z.tag == SP_TAG_NIL) return z;
  if (z.tag != SP_TAG_BIGINT) {
    z = sp_enum_window_count_num(z, n, cons);
    return cons || z.tag == SP_TAG_NIL ? z : sp_enum_window_count(z, n, cons);
  }
  sp_Bigint *b = (sp_Bigint *)z.v.p; SP_GC_ROOT(b);
  sp_Bigint *m = sp_bigint_new_int(cons ? 1 - n : n - 1); SP_GC_ROOT(m);
  b = sp_bigint_add(b, m);
  if (cons) return sp_bigint_sign(b) < 0 ? sp_box_int(0) : sp_enum_count_box(b);
  m = sp_bigint_new_int(n);
  return sp_enum_count_box(sp_bigint_div(b, m));
}
/* The size of one made over a generator: the source's, asked when it is, as
   CRuby's size function does; each_slice's and each_cons's is the count of
   their windows, and a cycle is endless unless there is nothing to repeat. */
static sp_RbVal sp_enum_derived_size(sp_Enumerator *e) {
  const sp_EnumDirect *direct = (const sp_EnumDirect *)e->gen_cap;
  int windows = direct->pull == sp_enum_regroup_pull, cycle = direct->pull == sp_enum_cycle_pull;
  if (!windows && !cycle && direct->pull != sp_enum_with_index_pull && direct->pull != sp_enum_entries_pull &&
      direct->pull != sp_enum_with_object_pull) return sp_box_nil();
  SP_GC_ROOT(e);
  const sp_EnumDerivedRun *run = (const sp_EnumDerivedRun *)direct;
  sp_RbVal z = sp_Enumerator_size(run->source);
  if (cycle) return sp_enum_cycle_size(z, run->cons ? sp_box_int(run->arg) : sp_box_nil());
  return windows ? sp_enum_window_count(z, run->arg, run->cons) : z;
}

sp_Enumerator *sp_enum_own(sp_Enumerator *e, sp_RbVal v) {
  if (!e) return e;
  if (e->gen == sp_enum_direct_generate && ((sp_EnumDirect *)e->gen_cap)->pull == sp_enum_regroup_pull) {
    const sp_EnumDerivedRun *run = (const sp_EnumDerivedRun *)e->gen_cap;
    return sp_enum_own_windows(e, v, run->arg, run->cons);
  }
  sp_gc_wb((void *)e);
  e->size_own = 3; e->size_nil = FALSE; e->size = v;
  return e;
}
sp_Enumerator *sp_Enumerator_regroup_gen(sp_Enumerator *e, sp_int n, sp_bool cons) {
  SP_GC_ROOT(e);
  /* an arithmetic sequence knows its size without a walk, and so do its groups */
  sp_RbVal size = sp_box_nil();
  if (e && e->is_aseq && e->size.tag == SP_TAG_INT && n > 0) {
    sp_int z = e->size.v.i;
    size = sp_box_int(cons ? (z >= n ? z - n + 1 : 0) : z / n + (z % n != 0));
  }
  else if (e && e->is_aseq && e->size.tag == SP_TAG_FLT) size = e->size;
  /* the windows of an endless Integer Range are endless too */
  else if (e && e->source.tag == SP_TAG_OBJ && e->source.cls_id == SP_BUILTIN_RANGE && e->source.v.p &&
           ((sp_Range *)e->source.v.p)->noend) size = sp_box_float(1.0 / 0.0);
  sp_Enumerator *r = sp_enum_derived(e, sp_enum_regroup_pull, n, cons, size);
  SP_GC_ROOT(r);
  const char *m = sp_sprintf(cons ? "each_cons(%lld)" : "each_slice(%lld)", (long long)n);
  sp_gc_wb(r);
  if (e) r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
  r->meth = m;
  if (e) sp_enum_set_insp(r, r->source, m, 0, sp_box_nil());
  return r;
}

/* regroup_gen over the items of a receiver that is no Enumerator: a walk answers the receiver */
sp_Enumerator *sp_Enumerator_regroup_over(sp_Enumerator *src, sp_int n, sp_bool cons, sp_RbVal recv) {
  SP_GC_ROOT(src); SP_GC_ROOT_RBVAL(recv);
  sp_Enumerator *r = sp_Enumerator_regroup_gen(src, n, cons);
  SP_GC_ROOT(r);
  sp_EnumDerivedRun *capture = (sp_EnumDerivedRun *)r->gen_cap;
  sp_gc_wb(capture);
  capture->memo = recv;
  return r;
}

sp_Enumerator *sp_Enumerator_with_index(sp_Enumerator *e, sp_int off) {
  /* one over a String handle pairs its items again at each walk */
  if (sp_enum_live(e)) return sp_enum_derive(e, SP_ENUM_DER_PAIRS, off);
  /* A Hash cursor can skip deleted keys. Count the yielded entries. */
  sp_bool hash_walk = sp_enum_hash_each(e);
  /* ...and one over an Array pairs the Array's elements as it is walked */
  if (SP_UNLIKELY(e && e->str_tail) && !hash_walk && sp_enum_str(e)->has_ary && sp_enum_str(e)->ary_kind == SP_ENUM_ARY_EACH) {
    SP_GC_ROOT(e);
    const char *m = off ? sp_sprintf("with_index(%lld)", (long long)off) : SPL("with_index");
    sp_Enumerator *r = sp_enum_ary_new(sp_enum_str(e)->ary, SP_ENUM_ARY_PAIRS, off, m);
    r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return sp_enum_inherit_size(r, e);
  }
  /* (any other over an Array or a Hash is read as this one is walked, as a generator is) */
  if (e && (e->gen || e->endless || sp_enum_ary_read_live(e))) {
    sp_Enumerator *r = sp_enum_derived(e, sp_enum_with_index_pull, off, FALSE, e->size);
    r->yields_pair = SP_PAIR_EACH;
    sp_enum_set_insp(r, sp_box_obj(e, SP_BUILTIN_ENUMERATOR), SPL("with_index"), off ? 1 : 0, sp_box_int(off));
    return r;
  }
  sp_PolyArray *src = e ? e->items : NULL;
  sp_int n = src ? src->len : 0;
  /* Root the source enumerator (a temp `arr.each` is otherwise unreachable): the
     sp_PolyArray_new below can collect it and free src mid-loop -> use-after-free
     of src->data[i] under GC stress. Rooting `e` keeps src alive transitively --
     sp_Enumerator_scan marks e->items and the GC is non-moving. */
  SP_GC_ROOT(e);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  for (sp_int i = 0; i < n; i++) {
    sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
    sp_PolyArray_push(pair, sp_enum_step_item(e->yields_pair, src->data[i]));
    sp_PolyArray_push(pair, sp_box_int(off + i));
    sp_PolyArray_push(out, sp_box_poly_array(pair));
  }
  /* its receiver is the Enumerator it pairs, which its inspect nests
     (`#<Enumerator: #<Enumerator: 1..3:map>:with_index>`) and whose each's
     answer its each answers (sp_enum_walk_result) */
  { const char *m = off ? sp_sprintf("with_index(%lld)", (long long)off) : SPL("with_index");
    SP_GC_ROOT_STR(m);
    sp_Enumerator *r = sp_Enumerator_new_from_items(out);
    sp_gc_wb((void *)r);
    r->source = e ? sp_box_obj(e, SP_BUILTIN_ENUMERATOR) : sp_box_nil(); r->meth = m;
    r->yields_pair = TRUE; return sp_enum_inherit_size(r, e); }
}
sp_Enumerator *sp_Enumerator_new_gen(void (*gen)(sp_Fiber *), void *cap, sp_RbVal size) {SP_GC_ROOT_RBVAL(size);
  /* (Enumerator.new keeps a Float size other than Infinity, and a Rational, as an Integer) */
  if (SP_UNLIKELY(size.tag == SP_TAG_OBJ)) { SP_GC_ROOT(cap); size = sp_enum_size_rat_int(size); }
  if (SP_UNLIKELY(size.tag == SP_TAG_FLT) && size.v.f != 1.0 / 0.0) {
    if (size.v.f - size.v.f != 0) sp_raise_cls("FloatDomainError", size.v.f != size.v.f ? "NaN" : "-Infinity");
    SP_GC_ROOT(cap);
    size = sp_enum_float_count(__builtin_trunc(size.v.f));
  }
  sp_Enumerator *e = (sp_Enumerator *)sp_gc_alloc(sizeof(sp_Enumerator), NULL, sp_Enumerator_scan);
  e->items = NULL; e->cursor = 0; e->gen = gen; e->gen_cap = cap; e->fib = NULL; e->peeked = FALSE; e->size = size; e->feed = sp_box_nil(); e->has_feed = FALSE; e->gen_result = sp_box_nil(); e->source = sp_box_nil(); e->meth = SPL("each");
  e->re_home = sp_fiber_re_home();
  e->re_thread = sp_thread_cur_id();
  return e;
}
/* Blockless Dir.foreach and Dir.each_child: each run reads its own entries,
   so #to_a and #rewind do not borrow another run's cursor. Path coercion,
   opening and reading are deferred until the first pull. each_child's run
   leaves out "." and "..". */
typedef struct {
  sp_RbVal path, encoding;
  const char *(*get_path)(sp_RbVal);
  int children;
} sp_DirForeachCap;
static void sp_dir_foreach_scan(void *p) {
  sp_DirForeachCap *cap = (sp_DirForeachCap *)p;
  sp_mark_rbval(cap->path); sp_mark_rbval(cap->encoding);
}
static void sp_dir_foreach_gen(sp_Fiber *f) {
  sp_DirForeachCap *cap = (sp_DirForeachCap *)f->user_data;
  SP_GC_ROOT(cap);
  const char *path = cap->get_path(cap->path);
  SP_GC_ROOT_STR(path);
  if (!path) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  int binary = 0;
  if (cap->encoding.tag != SP_TAG_NIL) {
    sp_RbVal enc = sp_encoding_find(cap->encoding);
    binary = enc.tag == SP_TAG_ENCODING && enc.v.s && strcmp(enc.v.s, "ASCII-8BIT") == 0;
  }
  /* The entries are read and the directory closed on the first pull, so a
     run the consumer stops early (first, take, a break) holds no descriptor. */
  sp_Dir *dir = sp_Dir_new(path);
  SP_GC_ROOT(dir);
  sp_PolyArray *names = sp_PolyArray_new();
  SP_GC_ROOT(names);
  const char *name = NULL;
  SP_GC_ROOT_STR(name);
  while ((name = sp_Dir_read(dir)) != NULL) {
    if (cap->children && (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)) continue;
    if (binary) sp_str_as_binary(name);
    else if (cap->encoding.tag != SP_TAG_NIL) sp_str_as_text(name);
    sp_PolyArray_push(names, sp_box_str_new(name));
  }
  sp_Dir_close(dir);
  for (sp_int i = 0; i < names->len; i++) sp_Fiber_yield(names->data[i]);
  f->yielded_value = sp_box_nil();
}
const char *sp_poly_inspect(sp_RbVal v);   /* lib/sp_poly_cold.c */
const char *sp_poly_to_s(sp_RbVal v);      /* lib/sp_poly_cold.c */
sp_Enumerator *sp_dir_foreach_enum(sp_RbVal path, sp_RbVal encoding,
                                  const char *(*get_path)(sp_RbVal), int children) {
  SP_GC_ROOT_RBVAL(path); SP_GC_ROOT_RBVAL(encoding);
  sp_DirForeachCap *cap = (sp_DirForeachCap *)sp_gc_alloc(sizeof *cap, NULL, sp_dir_foreach_scan);
  SP_GC_ROOT(cap);
  cap->path = path; cap->encoding = encoding; cap->get_path = get_path; cap->children = children;
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_dir_foreach_gen, cap, sp_box_nil()); SP_GC_ROOT(e);
  /* inspects as CRuby's: Dir:foreach("path") or Dir:foreach("path", encoding: NAME),
     Dir:each_child(...) likewise */
  const char *lbl = sp_str_concat(children ? SPL("each_child(") : SPL("foreach("), sp_poly_inspect(path)); SP_GC_ROOT_STR(lbl);
  /* the prefix goes into the rooted slot before to_s may allocate */
  if (encoding.tag != SP_TAG_NIL) {
    lbl = sp_str_concat(lbl, SPL(", encoding: "));
    lbl = sp_str_concat(lbl, sp_poly_to_s(encoding));
  }
  lbl = sp_str_concat(lbl, SPL(")"));
  return sp_enum_with_src(e, sp_box_class_name(SPL("Dir")), lbl);
}
/* Blockless Kernel#loop: an infinite Enumerator that yields nil forever (#3236).
   The generator is internal; only sp_loop_enum is exposed (spinel_rt.h). */
static void sp_loop_gen(sp_Fiber *f) {
  (void)f;
  for (;;) sp_Fiber_yield(sp_box_nil());
}
sp_Enumerator *sp_loop_enum(void) {
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_loop_gen, NULL, sp_box_nil());
  e->meth = SPL("loop");
  e->size = sp_box_float(1.0 / 0.0);   /* loop.size is Infinity */
  return e;
}
/* What a StopIteration that reached a pull walk over `run` does: 0, it is the program's, to raise; 1, it ends the walk;
   2, the walk goes on. One its own pull raised (`pulling`) ends it, but for one a program's generator raised in its
   body. One the block raised, Kernel#loop rescues. A program's generator gets it where it yielded, as the block runs
   there in CRuby: it can rescue it and finish, or yield again. */
int sp_enum_walk_stopped(sp_Enumerator *walk, int pulling, const char *cls, const char *msg, void *obj) {
  if (pulling) return !walk->gen || walk->gen == sp_enum_direct_generate || walk->gen_finished;
  sp_Enumerator *run = walk;
  sp_Fiber *fiber = walk->fib;
  sp_EnumDerivedRun *d = NULL;   /* the one that reads the generator */
  while (run && run->gen == sp_enum_direct_generate) {
    d = (sp_EnumDerivedRun *)run->gen_cap;
    /* (each_slice yields the group it holds once more after its source ends, so there it is raised) */
    if (d->direct.pull != sp_enum_with_index_pull && d->direct.pull != sp_enum_entries_pull &&
        d->direct.pull != sp_enum_with_object_pull && d->direct.pull != sp_enum_named_pull &&
        d->direct.pull != sp_enum_while_pull && !(d->direct.pull == sp_enum_regroup_pull && d->cons)) return 0;
    fiber = d->fiber;
    run = d->walk ? d->walk : d->source;
  }
  if (!run || !run->gen) return 0;
  if (sp_enum_reenum_base(run)->gen == sp_loop_gen) return 1;
  if (!fiber || !sp_Fiber_alive(fiber)) return 0;
  SP_GC_ROOT(walk); SP_GC_ROOT(fiber);
  sp_RbVal v = sp_Fiber_raise(fiber, cls, msg, obj);
  SP_GC_ROOT_RBVAL(v);
  sp_gc_wb(walk);
  if (!sp_Fiber_alive(fiber)) {
    if (run == walk) { walk->gen_finished = TRUE; walk->gen_result = v; }
    return 1;
  }
  if (!d) { walk->peeked = TRUE; walk->peek_val = v; return 2; }
  sp_gc_wb(d);
  d->has_again = TRUE; d->again = v;
  /* (a find or the like was left by the block, so it has no answer to the element) */
  for (run = walk; run && run->gen == sp_enum_direct_generate; run = d->walk ? d->walk : d->source) {
    d = (sp_EnumDerivedRun *)run->gen_cap;
    if (d->direct.pull == sp_enum_while_pull && d->index == 1) d->index = 0;
  }
  return 2;
}

/* IO codepoints, bytes, chars and lines are read when the Enumerator is
   walked, retaining its source. */
enum { SP_IO_EACH_CODEPOINT, SP_IO_EACH_BYTE, SP_IO_EACH_CHAR, SP_IO_EACH_LINE, SP_IO_REVERSE_LINE };
typedef struct { sp_File *io; int kind; const char *sep; sp_bool chomp; sp_int limit; } sp_IOCodepointCap;
static void sp_io_codepoint_scan(void *p) {
  sp_gc_mark(((sp_IOCodepointCap *)p)->io);
  if (((sp_IOCodepointCap *)p)->sep) sp_mark_string(((sp_IOCodepointCap *)p)->sep);
}
static void sp_io_codepoint_gen(sp_Fiber *f) {
  sp_IOCodepointCap *cap = (sp_IOCodepointCap *)f->user_data; SP_GC_ROOT(cap);
  const char *text = NULL; SP_GC_ROOT_STR(text);
  if (cap->kind == SP_IO_EACH_BYTE) {
    for (sp_oint b; !(b = sp_File_getbyte(cap->io)).nil;) sp_Fiber_yield(sp_box_int(b.v));
  }
  else if (cap->kind == SP_IO_EACH_LINE) {
    /* the separator is "\n", another String, or NULL (nil: to the end) */
    while ((text = sp_File_gets_sep(cap->io, cap->sep, cap->limit, cap->chomp)) != NULL)
      sp_Fiber_yield(sp_box_obj(sp_String_new_shared(text), SP_BUILTIN_STRBUF));
  }
  else if (cap->kind == SP_IO_REVERSE_LINE) {
    /* reverse_each reads the remaining lines when the walk starts */
    sp_PolyArray *lines = sp_PolyArray_new(); SP_GC_ROOT(lines);
    while ((text = sp_File_gets_sep(cap->io, cap->sep, 0, cap->chomp)) != NULL)
      sp_PolyArray_push(lines, sp_box_str_new(text));
    for (sp_int i = lines->len - 1; i >= 0; i--) sp_Fiber_yield(lines->data[i]);
  }
  else {
    while ((text = sp_File_getc(cap->io)) != NULL)
      sp_Fiber_yield(cap->kind == SP_IO_EACH_CHAR ? sp_box_str_new(text) : sp_box_int(sp_str_ord(text)));
  }
  sp_gc_wb((void *)f);
  f->yielded_value = sp_box_obj(cap->io, SP_BUILTIN_IO);
}
sp_Enumerator *sp_io_each_enumerator(sp_File *io, const char *meth) {SP_GC_ROOT(io);SP_GC_ROOT_STR(meth);
  sp_IOCodepointCap *cap = (sp_IOCodepointCap *)sp_gc_alloc(sizeof *cap, NULL, sp_io_codepoint_scan);
  SP_GC_ROOT(cap); cap->io = io;
  cap->kind = strcmp(meth, "each_byte") == 0 ? SP_IO_EACH_BYTE : strcmp(meth, "each_char") == 0 ? SP_IO_EACH_CHAR
            : strcmp(meth, "each_line") == 0 ? SP_IO_EACH_LINE
            : strcmp(meth, "reverse_each") == 0 ? SP_IO_REVERSE_LINE : SP_IO_EACH_CODEPOINT;
  cap->sep = sp_rs_default();
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_io_codepoint_gen, cap, sp_box_nil());
  return sp_enum_with_src(e, sp_box_obj(io, SP_BUILTIN_IO), meth);
}
/* each_line with a separator (NULL for nil), a limit (0 for none) and chomp,
   read as it is walked; its rewind seeks the stream back to its start as the
   other IO walks do */
sp_Enumerator *sp_io_line_enumerator_lim(sp_File *io, const char *sep, sp_int limit, sp_bool chomp) {SP_GC_ROOT(io);SP_GC_ROOT_STR(sep);
  sp_Enumerator *e = sp_io_each_enumerator(io, SPL("each_line"));
  SP_GC_ROOT(e);
  sp_IOCodepointCap *cap = (sp_IOCodepointCap *)e->gen_cap;
  sp_gc_wb((void *)cap);
  cap->sep = sep;
  cap->chomp = chomp;
  cap->limit = limit;
  return e;
}
sp_Enumerator *sp_io_line_enumerator(sp_File *io, const char *sep, sp_bool chomp) {
  return sp_io_line_enumerator_lim(io, sep, 0, chomp);
}
/* a boxed IO walked as an Enumerable: its each_line Enumerator, boxed (a
   seedless inject or reduce, builtins/enumerable.rb, takes its seed from
   the walk's first line) */
sp_RbVal sp_io_lines_enumerator(sp_File *io) {
  return sp_box_obj(sp_io_each_enumerator(io, SPL("each_line")), SP_BUILTIN_ENUMERATOR);
}
sp_Enumerator *sp_io_codepoint_enumerator(sp_File *io) {
  return sp_io_each_enumerator(io, SPL("each_codepoint"));
}
static void sp_io_codepoint_rewind(sp_Enumerator *e) {SP_GC_ROOT(e);
  sp_File *io = ((sp_IOCodepointCap *)e->gen_cap)->io;
  SP_IO_OPEN(io);
  FILE *fp = sp_io_enter(io);
  int r = fseeko(fp, 0, SEEK_SET);
  if (r == 0) clearerr(fp);
  sp_io_leave(io);
  if (r != 0) sp_raise_cls(sp_errno_class_name(errno), strerror(errno));
  io->lineno = 0;
}

/* A boxed Dir's block walk rewinds the handle, as CRuby's Dir#each does, and
   reads one entry at a time, so a break leaves the rest unread. */
static void sp_dir_each_gen(sp_Fiber *f) {
  sp_Dir *dir = (sp_Dir *)f->user_data; SP_GC_ROOT(dir);
  const char *entry = NULL; SP_GC_ROOT_STR(entry);
  sp_Dir_rewind(dir);
  while ((entry = sp_Dir_read(dir)) != NULL)
    sp_Fiber_yield(sp_box_str_new(entry));
  sp_gc_wb((void *)f);
  f->yielded_value = sp_box_obj(dir, SP_BUILTIN_DIR);
}
sp_RbVal sp_dir_each_enumerator(sp_Dir *dir) {SP_GC_ROOT(dir);
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_dir_each_gen, dir, sp_box_nil());
  SP_GC_ROOT(e);
  e = sp_enum_with_src(e, sp_box_obj(dir, SP_BUILTIN_DIR), SPL("each"));
  return sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
}

/* IO.copy_stream's read error: the Errno for e, named after the read alone. */
static SP_NORETURN void sp_io_copy_stream_raise(int e) {
  sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - read", strerror(e)));
}
/* IO.copy_stream(io, dst): the source IO's bytes to EOF. */
const char *sp_io_copy_stream_read(sp_File *f) {SP_GC_ROOT(f);
  SP_IO_OPEN(f);
  if (!sp_io_wait_readable(f)) return &("\xff" "")[1];
  if (f->own_buf || f->park == 2) return sp_slurp_stream_parked(f);
  int e;
  const char *r = sp_slurp_file_err(f, 0, &e);
  if (e) sp_io_copy_stream_raise(e);
  return r;
}

/* IO.copy_stream(src_path, dst_path): stream one file to another, byte count. */
sp_int sp_io_copy_stream(const char *src, const char *dst) {SP_GC_ROOT_STR(src);SP_GC_ROOT_STR(dst);
  FILE *in = sp_fopen_waits(src ? src : "", "rb");
  if (!in)
    sp_file_raise_errno("rb_sysopen", src ? src : "");
  FILE *out = sp_fopen_waits(dst ? dst : "", "wb");
  if (!out) { int e = errno; fclose(in); errno = e; sp_file_raise_errno("rb_sysopen", dst ? dst : ""); }
  char buf[8192]; size_t got; sp_int total = 0;
  while ((got = SP_SIG_BLOCKING(fread(buf, 1, sizeof buf, in))) > 0) { fwrite(buf, 1, got, out); total += (sp_int)got; }
  if (ferror(in)) { int e = errno; fclose(in); fclose(out); sp_io_copy_stream_raise(e); }
  fclose(in); fclose(out);
  return total;
}

/* Array#combination / permutation over an int array (lib-only; the recursion
   helpers stay file-static, the four entry points are declared in spinel_rt.h). */
static inline void sp_int_comb_emit(const sp_int *buf, sp_int k, sp_PtrArray *out) {
  sp_IntArray *cp = sp_IntArray_new_cap(k);
  if (k > 0) {
    memcpy(cp->data, buf, sizeof(sp_int) * (size_t)k);
    cp->len = k;
  }
  sp_PtrArray_push(out, cp);
}

static inline void sp_oint_comb_emit(const sp_oint *buf, sp_int k, sp_PtrArray *out) {
  sp_IntArray *cp = sp_IntArray_new_cap(k);
  for (sp_int i = 0; i < k; i++) sp_IntArray_push_o(cp, buf[i]);
  sp_PtrArray_push(out, cp);
}

static void sp_int_comb_go(const sp_int *sdata, sp_int n, sp_int start, sp_int rem,
                           sp_int *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = start; i < n; i++) {
      buf[depth] = sdata[i];
      sp_int_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = start; i <= n - rem; i++) {
    buf[depth] = sdata[i];
    sp_int_comb_go(sdata, n, i + 1, rem - 1, buf, depth + 1, k, out);
  }
}

static void sp_oint_comb_go(sp_IntArray *src, sp_int n, sp_int start, sp_int rem,
                            sp_oint *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = start; i < n; i++) {
      buf[depth] = sp_IntArray_oget(src, i);
      sp_oint_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = start; i <= n - rem; i++) {
    buf[depth] = sp_IntArray_oget(src, i);
    sp_oint_comb_go(src, n, i + 1, rem - 1, buf, depth + 1, k, out);
  }
}

static void sp_int_rcomb_go(const sp_int *sdata, sp_int n, sp_int start, sp_int rem,
                            sp_int *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = start; i < n; i++) {
      buf[depth] = sdata[i];
      sp_int_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = start; i < n; i++) {
    buf[depth] = sdata[i];
    sp_int_rcomb_go(sdata, n, i, rem - 1, buf, depth + 1, k, out);
  }
}

static void sp_oint_rcomb_go(sp_IntArray *src, sp_int n, sp_int start, sp_int rem,
                             sp_oint *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = start; i < n; i++) {
      buf[depth] = sp_IntArray_oget(src, i);
      sp_oint_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = start; i < n; i++) {
    buf[depth] = sp_IntArray_oget(src, i);
    sp_oint_rcomb_go(src, n, i, rem - 1, buf, depth + 1, k, out);
  }
}

static void sp_int_perm_go(const sp_int *sdata, sp_int n, sp_int rem, uint8_t *used,
                           sp_int *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = 0; i < n; i++) {
      if (used[i]) continue;
      buf[depth] = sdata[i];
      sp_int_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = 0; i < n; i++) {
    if (used[i]) continue;
    used[i] = 1;
    buf[depth] = sdata[i];
    sp_int_perm_go(sdata, n, rem - 1, used, buf, depth + 1, k, out);
    used[i] = 0;
  }
}

static void sp_oint_perm_go(sp_IntArray *src, sp_int n, sp_int rem, uint8_t *used,
                            sp_oint *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = 0; i < n; i++) {
      if (used[i]) continue;
      buf[depth] = sp_IntArray_oget(src, i);
      sp_oint_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = 0; i < n; i++) {
    if (used[i]) continue;
    used[i] = 1;
    buf[depth] = sp_IntArray_oget(src, i);
    sp_oint_perm_go(src, n, rem - 1, used, buf, depth + 1, k, out);
    used[i] = 0;
  }
}

static void sp_int_rperm_go(const sp_int *sdata, sp_int n, sp_int rem,
                            sp_int *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = 0; i < n; i++) {
      buf[depth] = sdata[i];
      sp_int_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = 0; i < n; i++) {
    buf[depth] = sdata[i];
    sp_int_rperm_go(sdata, n, rem - 1, buf, depth + 1, k, out);
  }
}

static void sp_oint_rperm_go(sp_IntArray *src, sp_int n, sp_int rem,
                             sp_oint *buf, sp_int depth, sp_int k, sp_PtrArray *out) {
  if (rem == 1) {
    for (sp_int i = 0; i < n; i++) {
      buf[depth] = sp_IntArray_oget(src, i);
      sp_oint_comb_emit(buf, k, out);
    }
    return;
  }
  for (sp_int i = 0; i < n; i++) {
    buf[depth] = sp_IntArray_oget(src, i);
    sp_oint_rperm_go(src, n, rem - 1, buf, depth + 1, k, out);
  }
}

sp_PtrArray *sp_IntArray_combination(sp_IntArray *a, sp_int k) {
  SP_GC_ROOT(a);
  if (!a || k < 0 || k > a->len) return sp_PtrArray_new();
  sp_int n = a->len;
  if (k == 0) {
    sp_PtrArray *out = sp_PtrArray_new_cap(1); SP_GC_ROOT(out);
    sp_PtrArray_push(out, sp_IntArray_new());
    return out;
  }
  sp_int est = sp_comb_binom_cap(n, k);
  sp_PtrArray *out = sp_PtrArray_new_cap(est); SP_GC_ROOT(out);
  if (!a->nilbits) {
    sp_int buf_sb[64];
    sp_int *buf = k <= 64 ? buf_sb : (sp_int *)malloc(sizeof(sp_int) * (size_t)k);
    if (!buf) sp_oom_die();
    sp_int_comb_go(a->data + a->start, n, 0, k, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  } else {
    sp_oint buf_sb[64];
    sp_oint *buf = k <= 64 ? buf_sb : (sp_oint *)malloc(sizeof(sp_oint) * (size_t)k);
    if (!buf) sp_oom_die();
    sp_oint_comb_go(a, n, 0, k, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  }
  return out;
}

sp_PtrArray *sp_IntArray_repeated_combination(sp_IntArray *a, sp_int k) {
  SP_GC_ROOT(a);
  if (!a || k < 0) return sp_PtrArray_new();
  sp_int n = a->len;
  if (k == 0) {
    sp_PtrArray *out = sp_PtrArray_new_cap(1); SP_GC_ROOT(out);
    sp_PtrArray_push(out, sp_IntArray_new());
    return out;
  }
  if (n == 0) return sp_PtrArray_new();
  if ((uintmax_t)k > SIZE_MAX / sizeof(sp_oint)) sp_oom_die();
  sp_int est = sp_comb_rcomb_cap(n, k);
  sp_PtrArray *out = sp_PtrArray_new_cap(est); SP_GC_ROOT(out);
  if (!a->nilbits) {
    sp_int buf_sb[64];
    sp_int *buf = k <= 64 ? buf_sb : (sp_int *)malloc(sizeof(sp_int) * (size_t)k);
    if (!buf) sp_oom_die();
    sp_int_rcomb_go(a->data + a->start, n, 0, k, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  } else {
    sp_oint buf_sb[64];
    sp_oint *buf = k <= 64 ? buf_sb : (sp_oint *)malloc(sizeof(sp_oint) * (size_t)k);
    if (!buf) sp_oom_die();
    sp_oint_rcomb_go(a, n, 0, k, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  }
  return out;
}

sp_PtrArray *sp_IntArray_repeated_permutation(sp_IntArray *a, sp_int k) {
  SP_GC_ROOT(a);
  if (!a || k < 0) return sp_PtrArray_new();
  sp_int n = a->len;
  if (k == 0) {
    sp_PtrArray *out = sp_PtrArray_new_cap(1); SP_GC_ROOT(out);
    sp_PtrArray_push(out, sp_IntArray_new());
    return out;
  }
  if (n == 0) return sp_PtrArray_new();
  if ((uintmax_t)k > SIZE_MAX / sizeof(sp_oint)) sp_oom_die();
  sp_int est = sp_comb_rperm_cap(n, k);
  sp_PtrArray *out = sp_PtrArray_new_cap(est); SP_GC_ROOT(out);
  if (!a->nilbits) {
    sp_int buf_sb[64];
    sp_int *buf = k <= 64 ? buf_sb : (sp_int *)malloc(sizeof(sp_int) * (size_t)k);
    if (!buf) sp_oom_die();
    sp_int_rperm_go(a->data + a->start, n, k, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  } else {
    sp_oint buf_sb[64];
    sp_oint *buf = k <= 64 ? buf_sb : (sp_oint *)malloc(sizeof(sp_oint) * (size_t)k);
    if (!buf) sp_oom_die();
    sp_oint_rperm_go(a, n, k, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  }
  return out;
}

sp_PtrArray *sp_IntArray_permutation(sp_IntArray *a, sp_int k) {
  SP_GC_ROOT(a);
  if (!a || k < 0 || k > a->len) return sp_PtrArray_new();
  sp_int n = a->len;
  if (k == 0) {
    sp_PtrArray *out = sp_PtrArray_new_cap(1); SP_GC_ROOT(out);
    sp_PtrArray_push(out, sp_IntArray_new());
    return out;
  }
  sp_int est = sp_comb_perm_cap(n, k);
  sp_PtrArray *out = sp_PtrArray_new_cap(est); SP_GC_ROOT(out);
  uint8_t used_sb[256];
  uint8_t *used;
  if (n <= 256) {
    memset(used_sb, 0, (size_t)n);
    used = used_sb;
  } else {
    used = (uint8_t *)calloc((size_t)n, 1);
    if (!used) sp_oom_die();
  }
  if (!a->nilbits) {
    sp_int buf_sb[64];
    sp_int *buf = k <= 64 ? buf_sb : (sp_int *)malloc(sizeof(sp_int) * (size_t)k);
    if (!buf) {
      if (used != used_sb) free(used);
      sp_oom_die();
    }
    sp_int_perm_go(a->data + a->start, n, k, used, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  } else {
    sp_oint buf_sb[64];
    sp_oint *buf = k <= 64 ? buf_sb : (sp_oint *)malloc(sizeof(sp_oint) * (size_t)k);
    if (!buf) {
      if (used != used_sb) free(used);
      sp_oom_die();
    }
    sp_oint_perm_go(a, n, k, used, buf, 0, k, out);
    if (buf != buf_sb) free(buf);
  }
  if (used != used_sb) free(used);
  return out;
}
sp_RbVal sp_enum_gen_pull(sp_Enumerator *e) {SP_GC_ROOT(e); sp_gc_wb((void*)e);
  if (e->gen == sp_enum_direct_generate && ((sp_EnumDirect *)e->gen_cap)->running) {
    sp_RbVal feed = e->has_feed ? e->feed : sp_box_nil();
    SP_GC_ROOT_RBVAL(feed);
    e->has_feed = FALSE;
    e->feed = sp_box_nil();
    sp_RbVal value;
    sp_EnumRunStep step = sp_enum_run_resume(e, &e->fib, feed, &value);
    if (step == SP_ENUM_RUN_YIELD) return value;
    sp_raise_stop_iteration(step == SP_ENUM_RUN_RETURN ? value : sp_box_nil());
  }
  if (e->gen_finished) sp_raise_stop_iteration(e->gen_result);
  /* An exception leaves a dead fiber without a completed iteration. */
  sp_RbVal feed = sp_box_nil();
  if (!e->fib || !sp_Fiber_alive(e->fib)) {
    e->fib = sp_Enumerator_new_fiber(e);
    if (!e->walk_slots) e->fib->walk = 0;   /* Enumerator#next: a fiber as Fiber.new makes it */
    sp_gc_wb(e);   /* creating the fiber can collect */
  } else {
    /* Only a run suspended at a yield can receive a pending feed. */
    if (e->has_feed) feed = e->feed;
    e->has_feed = FALSE;
    e->feed = sp_box_nil();
  }
  /* The resumed callback can rewind the cursor and clear its fiber. */
  sp_Fiber *fiber = e->fib;
  SP_GC_ROOT(fiber);
  sp_RbVal v = sp_Fiber_resume(fiber, feed);
  if (!sp_Fiber_alive(fiber)) {
    e->gen_finished = TRUE;
    e->gen_result = v;
    e->has_feed = FALSE;
    e->feed = sp_box_nil();
    sp_gc_wb(e);
    sp_raise_stop_iteration(v);
  }
  return v;
}
static void sp_enum_bsearch_advance(sp_Enumerator *e) {
  if (!e->bsearch_waiting) return;
  sp_RbVal v = e->has_feed ? e->feed : sp_box_nil();
  e->has_feed = FALSE; e->feed = sp_box_nil();
  if (v.tag == SP_TAG_INT) {
    if (v.v.i == 0) { e->bsearch_result = e->bsearch_src->data[e->bsearch_mid]; e->bsearch_hi = e->bsearch_mid - 1; }
    else if (v.v.i < 0) e->bsearch_hi = e->bsearch_mid - 1;
    else e->bsearch_lo = e->bsearch_mid + 1;
  }
  else if (v.tag == SP_TAG_FLT) {
    if (v.v.f == 0.0) { e->bsearch_result = e->bsearch_src->data[e->bsearch_mid]; e->bsearch_hi = e->bsearch_mid - 1; }
    else if (v.v.f < 0.0) e->bsearch_hi = e->bsearch_mid - 1;
    else e->bsearch_lo = e->bsearch_mid + 1;
  }
  else if (v.tag != SP_TAG_NIL && !(v.tag == SP_TAG_BOOL && !v.v.b)) {
    e->bsearch_result = e->bsearch_src->data[e->bsearch_mid];
    e->bsearch_hi = e->bsearch_mid - 1;
  }
  else e->bsearch_lo = e->bsearch_mid + 1;
  e->bsearch_waiting = FALSE;
}
/* The walk of a blockless bsearch's Enumerator that a boxed receiver's each
   runs (sp_poly_iter_walk): each step's element is the one the block's
   answer for the step before leads to (the feed), as sp_enum_bsearch_next
   steps; at the end the walk returns the element found, nil for none,
   which the each answers */
typedef struct {
  sp_EnumDirect direct;
  sp_Enumerator *search;       /* a copy of the search, which this run moves */
} sp_BsearchRun;
static void sp_bsearch_run_scan(void *p) {
  sp_BsearchRun *run = (sp_BsearchRun *)p;
  sp_mark_rbval(run->direct.last);
  if (run->search) sp_gc_mark(run->search);
}
static sp_EnumDirect *sp_bsearch_run_fresh(sp_EnumDirect *direct) {
  sp_BsearchRun *source = (sp_BsearchRun *)direct;
  SP_GC_ROOT(source);
  sp_BsearchRun *run = (sp_BsearchRun *)sp_gc_alloc(sizeof *run, NULL, sp_bsearch_run_scan);
  SP_GC_ROOT(run);
  run->direct.fresh = direct->fresh;
  run->direct.pull = direct->pull;
  sp_Enumerator *s = sp_Enumerator_dup(source->search);
  sp_gc_wb((void *)run);
  run->search = s;
  s->sized_of = NULL;   /* (the walk's own copy: its start is no rewind of the Enumerator it was made from) */
  sp_Enumerator_rewind(s);
  return &run->direct;
}
static sp_EnumRunStep sp_bsearch_run_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  sp_BsearchRun *run = (sp_BsearchRun *)direct;
  SP_GC_ROOT(run); SP_GC_ROOT_RBVAL(feed);
  sp_Enumerator *e = run->search;
  /* (a find-any block's 0 is the element found: the search ends there, as the block form's does) */
  if (e->bsearch_waiting && ((feed.tag == SP_TAG_INT && feed.v.i == 0) || (feed.tag == SP_TAG_FLT && feed.v.f == 0.0))) {
    e->bsearch_waiting = FALSE;
    *out = e->bsearch_src->data[e->bsearch_mid];
    return SP_ENUM_RUN_RETURN;
  }
  if (e->bsearch_waiting) { sp_gc_wb((void *)e); e->feed = feed; e->has_feed = TRUE; }
  sp_enum_bsearch_advance(e);
  if (e->bsearch_lo > e->bsearch_hi) { *out = e->bsearch_result; return SP_ENUM_RUN_RETURN; }
  e->bsearch_mid = e->bsearch_lo + (e->bsearch_hi - e->bsearch_lo + 1) / 2;
  e->bsearch_waiting = TRUE;
  *out = e->bsearch_src->data[e->bsearch_mid];
  return SP_ENUM_RUN_YIELD;
}
sp_Enumerator *sp_enum_bsearch_walk(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_BsearchRun *saved = (sp_BsearchRun *)sp_gc_alloc(sizeof *saved, NULL, sp_bsearch_run_scan);
  SP_GC_ROOT(saved);
  saved->direct.fresh = sp_bsearch_run_fresh;
  saved->direct.pull = sp_bsearch_run_pull;
  sp_gc_wb((void *)saved);
  saved->search = e;
  sp_Enumerator *w = sp_Enumerator_new_direct(&saved->direct, sp_box_nil());
  SP_GC_ROOT(w);
  sp_enum_with_src(w, e->source, SPL("bsearch"));
  return w;
}
static sp_RbVal sp_enum_bsearch_next(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_enum_bsearch_advance(e);
  if (e->bsearch_lo > e->bsearch_hi) sp_raise_stop_iteration(e->bsearch_result);
  e->bsearch_mid = e->bsearch_lo + (e->bsearch_hi - e->bsearch_lo + 1) / 2;
  e->bsearch_waiting = TRUE;
  return e->bsearch_src->data[e->bsearch_mid];
}
/* What a materialized Enumerator's each returns, StopIteration#result at
   its end: its source, or a blockless each_with_object's memo */
sp_RbVal sp_enum_value_walk_stop(sp_Enumerator *e, int *ok);   /* sp_poly_cold.c */
sp_bool sp_enum_feed_taken(sp_Enumerator *e, sp_PolyArray *items, sp_int at);
sp_Enumerator *sp_enum_fed_source(sp_Enumerator *e, sp_Enumerator *src);
static sp_RbVal sp_enum_each_value(sp_Enumerator *e);
/* The end of a materialized e's #next run: what the walk answered is made once and kept, the result of every StopIteration until #rewind */
static void sp_enum_run_end(sp_Enumerator *e) {
  if (!e->fed_end) {
    SP_GC_ROOT(e);
    sp_RbVal v = sp_enum_each_value(e);
    sp_gc_wb((void *)e);
    e->gen_result = v;
    e->fed_end = TRUE;
  }
  sp_raise_stop_iteration(e->gen_result);
}
/* The end of the step taken last, at the start of the next one, by the value fed for it: one that ends the walk raises its end */
static void sp_enum_take_feed(sp_Enumerator *e) {
  if (e->cursor <= 0 || (!e->has_feed && e->gen_result.tag == SP_TAG_NIL)) return;
  if (sp_enum_feed_taken(e, e->items, e->items && e->cursor <= e->items->len ? e->cursor - 1 : -1))
    sp_enum_run_end(e);
}
static sp_RbVal sp_enum_each_value(sp_Enumerator *e) {
  if (e->fed_end) return e->gen_result;
  if (e->meth && !strcmp(e->meth, "each_with_object")) return e->gen_result;
  /* a walk answering by its block's values: the walk with each value nil */
  { int ok = 0; sp_RbVal r = sp_enum_value_walk_stop(e, &ok); if (ok) return r; }
  /* an Enumerator's each_with_index or with_index: what that Enumerator's
     each answers */
  if (e->meth && (!strcmp(e->meth, "each_with_index") || !strncmp(e->meth, "with_index", 10)) &&
      e->source.tag == SP_TAG_OBJ && e->source.cls_id == SP_BUILTIN_ENUMERATOR && e->source.v.p) {
    sp_Enumerator *src = (sp_Enumerator *)e->source.v.p;
    /* (over an Array, the elements its #next run paired) */
    if (SP_UNLIKELY(e->str_tail)) src = sp_enum_ary_run_source(e, src);
    src = sp_enum_fed_source(e, src);
    return sp_enum_each_value(src);
  }
  return sp_enum_source_answer(e);
}
sp_RbVal sp_enum_next_item(sp_Enumerator *e) {SP_GC_ROOT(e);
  /* (an each or reverse_each over an Array reads it a step at a time) */
  if (SP_UNLIKELY(e->str_tail)) { sp_RbVal v; if (sp_enum_ary_pull(e, FALSE, &v)) return v; }
  if (e->is_bsearch) {
    if (e->peeked) { e->peeked = FALSE; e->bsearch_waiting = TRUE; return e->peek_val; }
    return sp_enum_bsearch_next(e);
  }
  if (e->gen) {
    if (e->peeked) { e->peeked = FALSE; return e->peek_val; }
    return sp_enum_gen_pull(e);
  }
  if (e->peeked) {
    if (SP_UNLIKELY(e->live && !e->items)) return sp_enum_live_step(e, FALSE);
    e->peeked = FALSE;
    return e->items->data[e->cursor++];
  }
  if (e->gen_finished) sp_enum_run_end(e);
  sp_enum_take_feed(e);
  if (e->endless && e->items && e->items->len > 0 && e->cursor >= e->items->len) e->cursor = 0;
  if (SP_UNLIKELY(e->str_bytewise && !e->live && e->items)) {   /* (a walk's copy: the String's bytes as they are now) */
    sp_RbVal v;
    if (sp_enum_str_byte_at(e, e->cursor, &v)) { e->cursor++; return v; }
    e->cursor = e->items->len;
  }
  if (!e->items || e->cursor >= e->items->len) {
    /* (a live Enumerator keeps no items of its own: its run is its own) */
    if (SP_UNLIKELY(e->live)) return sp_enum_live_next(e);
    if (e->has_feed) { e->has_feed = FALSE; e->feed = sp_box_nil(); }
    e->gen_finished = TRUE;
    sp_enum_run_end(e);
  }
  return e->items->data[e->cursor++];
}
sp_RbVal sp_enum_peek_item(sp_Enumerator *e) {SP_GC_ROOT(e); sp_gc_wb((void*)e);
  if (SP_UNLIKELY(e->str_tail)) { sp_RbVal v; if (sp_enum_ary_pull(e, TRUE, &v)) return v; }
  if (e->is_bsearch) {
    if (!e->peeked) {
      sp_enum_bsearch_advance(e);
      if (e->bsearch_lo > e->bsearch_hi) sp_raise_stop_iteration(e->bsearch_result);
      e->bsearch_mid = e->bsearch_lo + (e->bsearch_hi - e->bsearch_lo + 1) / 2;
      e->peek_val = e->bsearch_src->data[e->bsearch_mid]; e->peeked = TRUE;
    }
    return e->peek_val;
  }
  if (e->gen) {
    if (!e->peeked) { e->peek_val = sp_enum_gen_pull(e); sp_gc_wb((void*)e); e->peeked = TRUE; }
    return e->peek_val;
  }
  if (e->peeked) {
    if (SP_UNLIKELY(e->live && !e->items)) return sp_enum_live_step(e, TRUE);
    return e->items->data[e->cursor];
  }
  if (e->gen_finished) sp_enum_run_end(e);
  sp_enum_take_feed(e);
  if (e->endless && e->items && e->items->len > 0 && e->cursor >= e->items->len) { sp_gc_wb((void*)e); e->cursor = 0; }
  if (!e->items || e->cursor >= e->items->len) {
    if (SP_UNLIKELY(e->live)) return sp_enum_live_step(e, TRUE);
    if (e->has_feed) { e->has_feed = FALSE; e->feed = sp_box_nil(); }
    e->gen_finished = TRUE;
    sp_enum_run_end(e);
  }
  e->peeked = TRUE;
  return e->items->data[e->cursor];
}
/* (rewinding a call's Enumerator rewinds the Enumerator the call was made on, too) */
sp_Enumerator *sp_Enumerator_rewind(sp_Enumerator *e) { sp_gc_wb((void*)e);
  if (!e) return NULL;
  sp_RbVal over = e->sized_of ? sp_box_obj(e->sized_of, SP_BUILTIN_ENUMERATOR) : e->insp_meth ? e->insp_src : e->source;
  if (over.tag == SP_TAG_OBJ && over.cls_id == SP_BUILTIN_ENUMERATOR && over.v.p && over.v.p != (void *)e) {
    SP_GC_ROOT(e);
    sp_Enumerator_rewind((sp_Enumerator *)over.v.p);
  }
  if (e->gen == sp_io_codepoint_gen) sp_io_codepoint_rewind(e);
  if (e->gen) { e->fib = NULL; e->gen_finished = FALSE; e->peeked = FALSE; e->gen_result = sp_box_nil(); }
  else {
    e->cursor = 0; e->gen_finished = FALSE; e->peeked = FALSE;
    sp_enum_run_clear(e);
    if (SP_UNLIKELY(e->live)) sp_enum_live_rewind(e);
    else if (e->str_tail && sp_enum_str(e)->ary_hash) sp_enum_str(e)->ext = NULL;
  }
  if (e->is_bsearch) { e->bsearch_lo = 0; e->bsearch_hi = e->bsearch_src ? e->bsearch_src->len - 1 : -1; e->bsearch_mid = -1; e->bsearch_waiting = FALSE; e->bsearch_result = sp_box_nil(); e->peeked = FALSE; }
  e->feed = sp_box_nil(); e->has_feed = FALSE;
  return e;
}
sp_RbVal sp_enum_feed_value(sp_Enumerator *e, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(e);
  if (!e) return sp_box_nil();
  if (sp_enum_hash_each(e)) e = sp_enum_hash_cursor(e);
  sp_gc_wb(e);
  if (e->has_feed) sp_raise_cls("TypeError", (&("\xff" "feed value already set")[1]));
  e->feed = v; e->has_feed = TRUE;
  return sp_box_nil();
}
/* Collect a fresh generator walk into its caller's rooted Array. A
   negative limit means the consumer asked for the whole walk. */
static void sp_enum_collect_generator(sp_Enumerator *e, sp_PolyArray *r, sp_int limit, sp_bool steps) {
  e = sp_enum_prepare_run(e); SP_GC_ROOT(e);
  sp_Fiber *fiber = NULL;
  SP_GC_ROOT(fiber);
  while (limit < 0 || r->len < limit) {
    sp_RbVal v;
    if (sp_enum_run_resume(e, &fiber, sp_box_nil(), &v) != SP_ENUM_RUN_YIELD) break;
    sp_PolyArray_push(r, steps ? v : sp_enum_step_item(e->yields_pair, v));
  }
  sp_enum_run_close(e, fiber);
}
sp_PolyArray *sp_Enumerator_take(sp_Enumerator *e, sp_int n) {SP_GC_ROOT(e);
  if (n < 0) sp_raise_cls("ArgumentError", "attempt to take negative size");
  /* (Enumerable#take and #first make their Array of n before the walk, enum_take, enum_first) */
  if (n > SP_ARY_MAX_SIZE) sp_ary_size_too_big();
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  if (n == 0) return r;
  if (e->gen) {
    sp_enum_collect_generator(e, r, n, FALSE);
    return r;
  }
  e = sp_enum_walk(e);   /* (a live one's walk reads a copy of its own) */
  sp_int lim = e->items ? e->items->len : 0;
  /* an argless cycle repeats its round as far as n reaches */
  if (e->endless && lim > 0) {
    for (sp_int i = 0; i < n; i++)
      sp_PolyArray_push(r, sp_enum_step_item(e->yields_pair, e->items->data[i % lim]));
    return r;
  }
  if (n < lim) lim = n;
  for (sp_int i = 0; i < lim; i++)
    sp_PolyArray_push(r, sp_enum_step_item(e->yields_pair, e->items->data[i]));
  return r;
}
sp_PolyArray *sp_enum_to_a(sp_Enumerator *e, sp_bool steps) {
  SP_GC_ROOT(e);   /* the allocation below can collect it */
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  if (!e) return r;
  if (e->gen) {
    sp_enum_collect_generator(e, r, -1, steps);
    return r;
  }
  e = sp_enum_walk(e);
  int pair = steps ? 0 : e->yields_pair;
  if (e->items) for (sp_int i = 0; i < e->items->len; i++)
    sp_PolyArray_push(r, sp_enum_step_item(pair, e->items->data[i]));
  return r;
}
sp_PolyArray *sp_Enumerator_to_a(sp_Enumerator *e) {
  return sp_enum_to_a(e, FALSE);
}
/* ---- Signal.trap delivery ----
   The handler only counts the delivery. It used to run the trap proc right
   there, and a signal from outside that landed while the program was inside
   malloc, the collector or stdio ran Ruby on top of a half-updated heap: a
   trap that allocates, sent USR1 in a loop while the program allocated,
   aborted on glibc's heap checks every run. The proc now runs where Ruby may
   run, as CRuby's does: in the single-threaded runtime at the safe points
   the compiler emits for a program that traps (a method's entry, a loop's
   back-edge: sp_sig_pending_flag), right after a Process.kill, and in the
   waits (sleep, the cooperative IO park, Thread.pass); in the threaded one
   the same until the program's first thread, and from then on a green thread
   of its own, parked on a wake pipe, so a trap runs while the main thread
   stays blocked in a read or a sleep. Nothing here but the two
   atomics and the write(2) is called from the handler. */
static int sp_sig_pending[SP_SIG_MAX];
extern volatile int sp_sig_pending_flag;   /* (lib/sp_alloc.c: sp_gc_alloc_nogc sets it too) */
/* #9222: the default SIGINT / SIGTERM's handler records a signal that
   arrives outside a blocking call (sp_sig_async_ok, sp_types.h) in
   sp_sig_default_pending, and the raise it makes goes through
   sp_sig_default_raiser (set by sp_sig_install_defaults) */
volatile int sp_sig_async_ok;
/* Nonzero while sp_process_spawn is between fork() and its return. A signal
   that arrives then is recorded and runs at the next safe point, after the
   caller has the child pid, so the ensure in Open3.__capture can wait for
   the child. Raised inside sp_process_spawn, the exception would leave
   before the caller had the pid. The counter is process-wide, so a spawn on
   one thread also delays signals for the other threads until the spawn
   returns. */
volatile int sp_sig_hold;
volatile int sp_sig_default_pending[2];   /* [0] SIGINT, [1] SIGTERM */
void (*sp_sig_default_raiser)(int);
/* Clears and returns one recorded default signal, SIGINT before SIGTERM as
   in CRuby's rb_get_next_signal. While the other slot is 1,
   sp_sig_pending_flag is set again, so the next safe point raises that
   signal. */
static int sp_sig_default_take(void) {
  int no = SP_ATOMIC_EXCHANGE(&sp_sig_default_pending[0], 0, __ATOMIC_ACQUIRE) ? SIGINT
         : SP_ATOMIC_EXCHANGE(&sp_sig_default_pending[1], 0, __ATOMIC_ACQUIRE) ? SIGTERM : 0;
  if (no && (sp_sig_default_pending[0] | sp_sig_default_pending[1]))
    SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
  return no;
}
/* A collection sp_gc_alloc_nogc could not run, asked of the next safe
   point: the safe points' flag is set, and the safe point collects
   (sp_gc_poll_collect) before it looks for a signal */
extern volatile int sp_gc_poll_due;   /* (lib/sp_alloc.c) */
void sp_gc_poll_collect(void);
static void sp_gc_poll_run(void) {
  if (!sp_gc_poll_due) return;
  sp_gc_poll_due = 0;
  sp_gc_poll_collect();
}
/* A safe point of a program that sets no trap: a collection asked of it
   runs, and a recorded default signal is raised. Returns while
   sp_sig_default_pending[0] and sp_sig_default_pending[1] are 0: after a
   collection, or after sp_sig_blocking_raise has raised the signal the
   flag was set for. */
void sp_sig_poll_raise(void) {
  SP_ATOMIC_STORE(&sp_sig_pending_flag, 0, __ATOMIC_RELAXED);
  sp_gc_poll_run();
  int no = sp_sig_default_take();
  if (!no) return;
  if (sp_sig_default_raiser) sp_sig_default_raiser(no);
  abort();
}
#ifndef SP_TLS_GROUP
extern SP_TLS void *sp_pending_exc_obj;
#endif
/* Single-threaded bare blocking syscalls (fcntl F_SETLKW, blocking FIFO open)
   need kernel semantics (EDEADLK, writer-connect wakeup) while still running
   Signal.trap procs on the normal guarded stack with no delivery gap.
   While armed, trapped signals temporarily drop SA_ONSTACK and SA_RESTART so
   a signal arriving just before or during the syscall lands on the normal
   stack (after SP_STACK_ASK(8192)), restores SA_ONSTACK and SA_RESTART,
   restores the pre-signal mask, and runs sp_sig_run_pending() on the normal
   stack. Clearing SA_RESTART ensures an interrupted syscall returns EINTR. */
typedef struct sp_sig_blocking_frame {
  struct sp_sig_blocking_frame *prev;
  sp_File *file;
  int (*try_call)(int fd, void *ctx);
  void *ctx;
  int saved_async;
  volatile sig_atomic_t active;
  volatile sig_atomic_t native;
  volatile sig_atomic_t armed;
#ifndef SP_NO_SIGNALS
  sigset_t saved_mask;
#endif
  unsigned char sigs[SP_SIG_MAX];
  int held;
  int parked;
  int fd;
  int mt;
} sp_sig_blocking_frame;

static volatile sig_atomic_t sp_sig_in_blocking;
static sp_sig_blocking_frame *volatile sp_sig_blocking_cur;
#if defined(SP_THREADS) && !defined(SP_NO_SIGNALS)
static pthread_t sp_sig_blocking_tid;
#endif

static void sp_sig_blocking_restore_handlers(sp_sig_blocking_frame *fr) {
#ifndef SP_NO_SIGNALS
  if (!fr->armed) return;
  fr->armed = 0;
  for (int no = 1; no < SP_SIG_MAX; no++) {
    if (!fr->sigs[no]) continue;
    fr->sigs[no] = 0;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sp_sig_c_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
#ifdef SA_ONSTACK
    sa.sa_flags |= SA_ONSTACK;
#endif
    sigaction(no, &sa, NULL);
  }
#else
  (void)fr;
#endif
}

static sp_sig_blocking_frame *sp_sig_blocking_suspend(void) {
  if (!SP_ATOMIC_EXCHANGE(&sp_sig_in_blocking, 0, __ATOMIC_ACQ_REL)) return NULL;
  sp_sig_blocking_frame *fr = sp_sig_blocking_cur;
  if (!fr) return NULL;
  sp_sig_blocking_cur = fr->prev;
  sp_sig_blocking_restore_handlers(fr);
  return fr;
}

/* The raise of the default SIGINT / SIGTERM (see sp_sig_default_handler
   below; sp_sig_install_defaults installs it as sp_sig_default_raiser). */
SP_NORETURN void sp_sig_default_raise(int no) {
  sp_sig_async_ok = 0;
  (void)sp_sig_blocking_suspend();
  if (no == SIGINT) sp_raise_cls("Interrupt", sp_exc_no_msg);   /* the message is empty, as the interrupt CRuby raises for the signal */
  sp_pending_exc_obj = sp_signal_exc_new(sp_box_int((sp_int)no));
  sp_raise_cls("SignalException", "SIGTERM");
}
#ifdef SP_THREADS
static int sp_sig_wake[2] = { -1, -1 };
static int sp_sig_thread_started;
/* SPINEL_WORKERS=1 (sp_sig_thread_start): the trap thread runs only when
   main pumps, in a wait, so a signal that comes while main computes is
   flagged for main's next poll as well, where the proc then runs on main,
   as CRuby runs every trap; the two take the signal with one exchange, so
   whichever comes first runs the proc and the other finds none. */
static volatile int sp_sig_flag_main_too;
#endif
static unsigned char sp_sig_thr_dflt[SP_SIG_MAX];   /* (beside sp_sig_threads_default) */
/* Fluxpinel's watch of a host build (fluxpinel/src/walk.c): the first is told
   of a default SIGINT or SIGTERM in the handler, the second runs in the child
   of a fork. NULL in a program that spinel compiles. */
void (*sp_sig_dflt_told_fn)(int);
void (*sp_sig_fork_child_fn)(void);
void sp_sig_run_pending(void);
void sp_sig_c_handler(int no) {
  if (no <= 0 || no >= SP_SIG_MAX) return;
  int e = errno;
  SP_ATOMIC_FETCH_ADD(&sp_sig_pending[no], 1, __ATOMIC_RELEASE);
  if (sp_sig_dflt_told_fn && sp_sig_thr_dflt[no]) sp_sig_dflt_told_fn(no);
#ifdef SP_THREADS
  int wfd = SP_ATOMIC_LOAD(&sp_sig_wake[1], __ATOMIC_ACQUIRE);
  if (wfd >= 0) { char b = 0; ssize_t w = write(wfd, &b, 1); (void)w; }
  if (wfd < 0 || SP_ATOMIC_LOAD(&sp_sig_flag_main_too, __ATOMIC_RELAXED)) {
    /* no thread yet: as below. A program that sets no trap polls the safe
       points' flag alone, and sp_safepoint runs what is pending on main
       (this order: sp_recompute_safepoint_flag, lib/sp_sched.c) */
    SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_SEQ_CST);
    SP_ATOMIC_STORE(&sp_safepoint_flag, 1, __ATOMIC_SEQ_CST);
  }
#else
  SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
#endif
  errno = e;
}

static int sp_sig_blocking_can_arm(void) {
#ifdef SP_NO_SIGNALS
  return 0;
#else
  if (sp_sched_other_threads_live()) return 0;
#ifdef SP_THREADS
  if (sp_sig_thread_started) return 0;
  if (SP_ATOMIC_LOAD(&sp_sig_wake[1], __ATOMIC_ACQUIRE) >= 0) return 0;
#endif
  return sp_sig_trap_set();
#endif
}

static void sp_sig_blocking_handler(int no);

#ifndef SP_NO_SIGNALS
/* Mask currently trapped signals plus SIGINT and SIGTERM, install
   sp_sig_blocking_handler with SA_ONSTACK and SA_RESTART cleared on currently
   trapped signals, and publish fr as the active blocking frame. */
static void sp_sig_blocking_arm_masked(sp_sig_blocking_frame *fr, sigset_t *old_mask) {
  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGINT);
  sigaddset(&mask, SIGTERM);
  memset(fr->sigs, 0, sizeof fr->sigs);
  for (int no = 1; no < SP_SIG_MAX; no++) {
    if (sp_trap_proc[no]) {
      fr->sigs[no] = 1;
      sigaddset(&mask, no);
    }
  }
#ifdef SP_THREADS
  pthread_sigmask(SIG_BLOCK, &mask, old_mask);
#else
  sigprocmask(SIG_BLOCK, &mask, old_mask);
#endif
  for (int no = 1; no < SP_SIG_MAX; no++) {
    if (!fr->sigs[no]) continue;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sp_sig_blocking_handler;
    sa.sa_mask = mask;
    sa.sa_flags = 0;
    sigaction(no, &sa, NULL);
  }
  fr->armed = 1;
  fr->prev = sp_sig_blocking_cur;
  sp_sig_blocking_cur = fr;
#ifdef SP_THREADS
  sp_sig_blocking_tid = pthread_self();
#endif
  SP_ATOMIC_STORE(&sp_sig_in_blocking, 1, __ATOMIC_SEQ_CST);
}
#endif

/* Installed on trapped signals during single-threaded blocking fcntl and FIFO
   open (after SP_STACK_ASK(8192)), with SA_ONSTACK and SA_RESTART cleared.
   Records the signal via sp_sig_c_handler, restores SA_ONSTACK, SA_RESTART,
   and the pre-signal mask, runs pending traps on the normal guarded stack,
   and re-arms fr while signals remain masked so sigreturn atomically unblocks
   them before resuming. */
static void sp_sig_blocking_handler(int no) {
  int e = errno;
#if defined(SP_THREADS) && !defined(SP_NO_SIGNALS)
  if (SP_ATOMIC_LOAD(&sp_sig_in_blocking, __ATOMIC_ACQUIRE) &&
      !pthread_equal(pthread_self(), sp_sig_blocking_tid)) {
    pthread_kill(sp_sig_blocking_tid, no);
    errno = e;
    return;
  }
#endif
  sp_sig_c_handler(no);
#ifndef SP_NO_SIGNALS
  if (!SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST) &&
      SP_ATOMIC_LOAD(&sp_sig_in_blocking, __ATOMIC_ACQUIRE)) {
    sp_sig_blocking_frame *fr = sp_sig_blocking_suspend();
    if (fr) {
      int saved_async = sp_sig_async_ok;
      sp_sig_async_ok = 0;
#ifdef SP_THREADS
      pthread_sigmask(SIG_SETMASK, &fr->saved_mask, NULL);
#else
      sigprocmask(SIG_SETMASK, &fr->saved_mask, NULL);
#endif
      for (;;) {
        sp_sig_run_pending();
        if (fr->file && SP_ATOMIC_LOAD(&fr->file->closed, __ATOMIC_ACQUIRE))
          sp_raise_cls("IOError", "closed stream");
        if (sp_sig_default_pending[0] | sp_sig_default_pending[1])
          sp_sig_blocking_raise();
        if (sp_sched_other_threads_live()) {
          fr->native = 1;
          sp_native_enter();
          break;
        }
        if (fr->active && sp_sig_blocking_can_arm()) {
          sp_sig_blocking_arm_masked(fr, NULL);
          sp_sig_async_ok = saved_async;
          if ((sp_sig_default_pending[0] | sp_sig_default_pending[1]) ||
              sp_sig_wait_pending()) {
            (void)sp_sig_blocking_suspend();
            sp_sig_async_ok = 0;
#ifdef SP_THREADS
            pthread_sigmask(SIG_SETMASK, &fr->saved_mask, NULL);
#else
            sigprocmask(SIG_SETMASK, &fr->saved_mask, NULL);
#endif
            continue;
          }
          break;
        }
        sigset_t dmask;
        sigemptyset(&dmask);
        sigaddset(&dmask, SIGINT);
        sigaddset(&dmask, SIGTERM);
#ifdef SP_THREADS
        pthread_sigmask(SIG_BLOCK, &dmask, NULL);
#else
        sigprocmask(SIG_BLOCK, &dmask, NULL);
#endif
        sp_sig_async_ok = saved_async;
        if (sp_sig_default_pending[0] | sp_sig_default_pending[1]) {
          sp_sig_async_ok = 0;
#ifdef SP_THREADS
          pthread_sigmask(SIG_SETMASK, &fr->saved_mask, NULL);
#else
          sigprocmask(SIG_SETMASK, &fr->saved_mask, NULL);
#endif
          sp_sig_blocking_raise();
          sp_sig_async_ok = saved_async;
        }
        break;
      }
    }
  }
#endif
  errno = e;
}

static int sp_sig_blocking_enter(sp_sig_blocking_frame *fr) {
  fr->prev = NULL;
  fr->native = 0;
  fr->armed = 0;
  memset(fr->sigs, 0, sizeof fr->sigs);
  fr->saved_async = sp_sig_async_ok;
  fr->active = 1;
#ifndef SP_NO_SIGNALS
  if (sp_sig_blocking_can_arm()) {
    sp_sig_blocking_arm_masked(fr, &fr->saved_mask);
    sp_sig_async_ok++;
    int pending = (sp_sig_default_pending[0] | sp_sig_default_pending[1]) ||
                  sp_sig_wait_pending();
    if (pending) {
      (void)sp_sig_blocking_suspend();
      sp_sig_async_ok = fr->saved_async;
    }
#ifdef SP_THREADS
    pthread_sigmask(SIG_SETMASK, &fr->saved_mask, NULL);
#else
    sigprocmask(SIG_SETMASK, &fr->saved_mask, NULL);
#endif
    if (pending || fr->native) return 0;
    return 1;
  }
#endif
  sp_sig_async_ok++;
  if (sp_sig_default_pending[0] | sp_sig_default_pending[1])
    sp_sig_blocking_raise();
  return 1;
}

static void sp_sig_blocking_leave(sp_sig_blocking_frame *fr) {
  if (!fr->active) return;
  int e = errno;
  if (fr->armed) {
    if (SP_ATOMIC_EXCHANGE(&sp_sig_in_blocking, 0, __ATOMIC_ACQ_REL)) {
      if (sp_sig_blocking_cur == fr) sp_sig_blocking_cur = fr->prev;
    }
    sp_sig_blocking_restore_handlers(fr);
  }
  if (sp_sig_blocking_cur == fr) sp_sig_blocking_cur = fr->prev;
  sp_sig_async_ok = fr->saved_async;
  fr->active = 0;
  if (fr->native) {
    fr->native = 0;
    sp_native_leave();
  }
  errno = e;
}

static void sp_sig_blocking_run_body(void *p) {
  sp_sig_blocking_frame *fr = (sp_sig_blocking_frame *)p;
  for (;;) {
    sp_sig_after_wait();
    if (sp_sched_other_threads_live()) { fr->mt = 1; return; }
    if (fr->file) {
      SP_IO_OPEN(fr->file);
      fr->fd = sp_io_fd_park_use(fr->file, &fr->parked);
      fr->held = 1;
    }
    if (!sp_sig_blocking_enter(fr) || fr->native) {
      sp_sig_blocking_leave(fr);
      if (fr->held) { sp_io_fd_park_unuse(fr->file, fr->parked); fr->held = 0; }
      continue;
    }
    int retry = fr->try_call(fr->fd, fr->ctx);
    int e = errno;
    sp_sig_blocking_leave(fr);
    if (fr->held) { sp_io_fd_park_unuse(fr->file, fr->parked); fr->held = 0; }
    errno = e;
    if (retry) continue;
    return;
  }
}

static int sp_sig_blocking_run(sp_File *file, int (*try_call)(int fd, void *ctx),
                               void (*on_exc)(void *ctx), void *ctx) {
  SP_STACK_ASK(8192);
  sp_sig_blocking_frame fr;
  memset(&fr, 0, sizeof fr);
  fr.file = file;
  fr.try_call = try_call;
  fr.ctx = ctx;
  fr.fd = -1;
  sp_exc_guard_state ex;
  if (sp_exc_call_guarded(sp_sig_blocking_run_body, &fr, &ex)) {
    sp_sig_blocking_leave(&fr);
    if (fr.held) {
      sp_io_fd_park_unuse(file, fr.parked);
      fr.held = 0;
    }
    if (on_exc) on_exc(ctx);
    sp_exc_replay(&ex);
  }
  return fr.mt;
}
/* The count of sp_sig_run_pending calls between their read of sp_sig_hold
   and their take of a recorded signal. A take adds to the count and then
   reads sp_sig_hold; sp_sig_hold_begin adds to sp_sig_hold and then waits
   for the count to reach zero. Both are sequentially consistent, so a take
   that read zero is over before the spawn forks, and a signal recorded
   after sp_sig_hold_begin returns is not taken until sp_sig_hold_end. The
   trap proc runs after the count is given back. sp_sig_run_pending runs
   with sp_sig_async_ok at 0, so the default handler records a signal that
   arrives during its take; sp_sig_blocking_raise, with sp_sig_async_ok
   raised, blocks SIGINT and SIGTERM for its take. */
static volatile int sp_sig_taking;
static int sp_sig_take_begin(void) {
  SP_ATOMIC_FETCH_ADD(&sp_sig_taking, 1, __ATOMIC_SEQ_CST);
  if (!SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST)) return 1;
  SP_ATOMIC_FETCH_SUB(&sp_sig_taking, 1, __ATOMIC_SEQ_CST);
  return 0;
}
static void sp_sig_take_end(void) { SP_ATOMIC_FETCH_SUB(&sp_sig_taking, 1, __ATOMIC_SEQ_CST); }
/* sp_sig_run_pending stopped with signals still recorded. The trap thread
   is woken by sp_sig_hold_end; with no trap thread the safe points' flag is
   set again. */
static void sp_sig_left_pending(void) {
#ifdef SP_THREADS
  if (SP_ATOMIC_LOAD(&sp_sig_wake[1], __ATOMIC_ACQUIRE) >= 0) return;
#endif
  SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
}
/* Before the raise of a default signal: the trapped signals recorded beside it
   run at the next safe point, whose flag the caller has cleared. */
static void sp_sig_rest_pending(void) {
  for (int no = 1; no < SP_SIG_MAX; no++)
    if (SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_ACQUIRE)) { sp_sig_left_pending(); return; }
}
/* The procs run on the main thread, where CRuby runs every trap, or on the
   trap thread, which hands a raise to main (sp_sig_thread_dispatch). Any
   other thread polls the same flag, and left to it would run the proc and
   die of its raise while main slept on: it only runs the collection asked of
   the safe point and leaves the signal recorded. */
#ifdef SP_THREADS
static sp_thread *sp_sig_trap_thread;
#endif
static int sp_sig_procs_here(void) {
#ifdef SP_THREADS
  sp_thread *cur = sp_Thread_current();
  return cur == NULL || cur == sp_Thread_main() || cur == sp_sig_trap_thread;
#else
  return 1;
#endif
}
/* The signals whose proc runs now. A second delivery of one reaches a thread
   that does not block it (the handler blocks it on the thread of the proc
   alone), is recorded, and would start the proc inside itself at a poll of
   the proc's own: it waits in the count until the proc leaves, by a return
   or a jump (sp_trap_call), or its fiber switches away (sp_sig_fiber_switch),
   and runs then. */
static int sp_sig_active[SP_SIG_MAX];
int sp_trap_has_room(void);       /* lib/sp_exc.c */
void sp_trap_check_depth(void);   /* lib/sp_exc.c */
/* The signals sp_sig_hold_end_run has claimed in sp_sig_active and not run yet */
static unsigned char sp_sig_claimed[SP_SIG_MAX];
static int sp_sig_nclaimed;
/* The signals sp_sig_claims_drop left and that have not run yet: a thread that
   finds one running on another leaves the higher ones to it (sp_sig_run_pending) */
static unsigned char sp_sig_dropped[SP_SIG_MAX];
/* Does a trap proc run now (or is one claimed, to run next)? Every other signal waits for it, as CRuby masks its trap
   interrupt while a trap's block runs: sp_sig_proc_left asks for the safe point that runs what was left. The store
   there and the loads here are sequentially consistent: a scan that saw the claim has its signal seen by the leaving. */
static int sp_sig_proc_runs(void) {
  for (int no = 1; no < SP_SIG_MAX; no++) if (SP_ATOMIC_LOAD(&sp_sig_active[no], __ATOMIC_SEQ_CST)) return 1;
  return 0;
}
void sp_sig_proc_left(int no) {
  int left = sp_sig_dropped[no];
  if (left) sp_sig_dropped[no] = 0;
  SP_ATOMIC_STORE(&sp_sig_active[no], 0, __ATOMIC_SEQ_CST);
  for (int k = 1; k < SP_SIG_MAX && !left; k++) left = SP_ATOMIC_LOAD(&sp_sig_pending[k], __ATOMIC_SEQ_CST) != 0;
  if (!left) return;
  SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
#ifdef SP_THREADS
  int wfd = SP_ATOMIC_LOAD(&sp_sig_wake[1], __ATOMIC_ACQUIRE);
  if (wfd >= 0) { char b = 0; ssize_t w = write(wfd, &b, 1); (void)w; }
#endif
}
/* Main is in sp_sig_hold_end_run, running one proc after another: a signal one of them sent is main's to run next, so
   the trap thread, which its delivery woke, leaves it (sp_sig_run_pending). sp_sig_main_left ends it, at the end or
   where a raise or a Fiber switch leaves, and asks for the safe point that runs what is still recorded. */
static volatile int sp_sig_main_runs;
void sp_sig_main_left(void) {
#ifdef SP_THREADS
  if (!SP_ATOMIC_LOAD(&sp_sig_main_runs, __ATOMIC_SEQ_CST) || sp_Thread_current() != sp_Thread_main()) return;
  SP_ATOMIC_STORE(&sp_sig_main_runs, 0, __ATOMIC_SEQ_CST);
  int left = 0;
  for (int no = 1; no < SP_SIG_MAX && !left; no++) left = SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_SEQ_CST) != 0;
  if (!left) return;
  SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
  int wfd = SP_ATOMIC_LOAD(&sp_sig_wake[1], __ATOMIC_ACQUIRE);
  if (wfd >= 0) { char b = 0; ssize_t w = write(wfd, &b, 1); (void)w; }
#endif
}
/* A raise leaves sp_sig_hold_end_run: what it claimed and has not run goes to
   the next safe point or to the trap thread. All of it is free before the
   hold ends, and sp_sig_drops tells a scan of the trap thread that has passed
   one of them to start again, so the order stays. Called where a trap proc
   leaves by a jump (sp_trap_call), so only main's jump counts. */
static unsigned sp_sig_drops;
void sp_sig_hold_begin(void);
void sp_sig_hold_end(void);
void sp_sig_claims_drop(void) {
  if (!sp_sig_nclaimed) return;
#ifdef SP_THREADS
  if (sp_Thread_current() != sp_Thread_main()) return;
#endif
  sp_sig_hold_begin();
  sp_sig_drops++;
  sp_sig_nclaimed = 0;
  for (int no = 1; no < SP_SIG_MAX; no++)
    if (sp_sig_claimed[no]) {
      sp_sig_claimed[no] = 0;
      sp_sig_dropped[no] = 1;
      SP_ATOMIC_STORE(&sp_sig_active[no], 0, __ATOMIC_RELEASE);
    }
  sp_sig_left_pending();
  sp_sig_hold_end();
}
static void sp_sig_block(int no) {
  sigset_t m; sigemptyset(&m); sigaddset(&m, no);
#ifdef SP_THREADS
  pthread_sigmask(SIG_BLOCK, &m, NULL);
#elif !defined(SP_NO_SIGNALS)
  sigprocmask(SIG_BLOCK, &m, NULL);
#else
  (void)m;
#endif
}
/* The trap procs open on fibers, each by the key of the fiber it runs on
   (sp_sig_fiber_key). A proc whose fiber switches away, by a Fiber.yield or
   a transfer inside it, gives up its signal's claim and unblocks the
   signal, so the next delivery runs the proc on the fiber running then, as
   CRuby runs it; a fiber switched back to takes the claims of its own open
   procs again (sp_sig_fiber_switch). Whether or not it gets a claim back, a
   delivery of a signal whose proc is open on the running fiber waits for
   that proc to leave (sp_sig_open_here), so the proc never starts inside
   itself. The mask is left as the switch finds it: the swapcontext backend
   saves a mask with each context, and the claims are what keep the procs
   apart. `held`: the proc holds its claim. One that found the claim taken
   when its fiber came back leaves it to its holder when it returns. The
   table is the process's, as a thread's fiber may go on in another OS
   thread. */
typedef struct { unsigned long long fiber; int no; int held; } sp_sig_open_t;
static sp_sig_open_t *sp_sig_open;
static int sp_sig_open_cap;
static volatile int sp_sig_open_lock;
int sp_sig_nopen;   /* read by sp_fiber_re_switch (lib/sp_fiber.c) */
static void sp_sig_open_take(void) {
  while (SP_ATOMIC_EXCHANGE(&sp_sig_open_lock, 1, __ATOMIC_ACQUIRE)) SP_CPU_RELAX();
}
static void sp_sig_open_give(void) { SP_ATOMIC_STORE(&sp_sig_open_lock, 0, __ATOMIC_RELEASE); }
/* A Fiber.new's uid, never reused, as an address may be. A thread's root
   fiber has none (uid 0) and lives as long as its thread: its address,
   tagged so it meets no uid. */
static unsigned long long sp_sig_fiber_key(const sp_Fiber *f) {
  return f && f->uid ? f->uid : (1ULL << 63) | (unsigned long long)(uintptr_t)f;
}
/* Is a proc of signal no open on the running fiber? */
static int sp_sig_open_here(int no) {
  if (!SP_ATOMIC_LOAD(&sp_sig_nopen, __ATOMIC_RELAXED)) return 0;
  unsigned long long me = sp_sig_fiber_key(sp_fiber_current);
  int found = 0;
  sp_sig_open_take();
  for (int i = 0; i < sp_sig_nopen && !found; i++)
    found = sp_sig_open[i].fiber == me && sp_sig_open[i].no == no;
  sp_sig_open_give();
  return found;
}
static void sp_sig_open_push(int no) {
  unsigned long long me = sp_sig_fiber_key(sp_fiber_current);
  sp_sig_open_take();
  if (sp_sig_nopen == sp_sig_open_cap) {
    int cap = sp_sig_open_cap ? sp_sig_open_cap * 2 : 8;
    sp_sig_open_t *n = (sp_sig_open_t *)realloc(sp_sig_open, (size_t)cap * sizeof *n);
    /* (not recorded: the proc keeps its claim across a switch) */
    if (!n) { sp_sig_open_give(); return; }
    sp_sig_open = n;
    sp_sig_open_cap = cap;
  }
  sp_sig_open[sp_sig_nopen].fiber = me;
  sp_sig_open[sp_sig_nopen].no = no;
  sp_sig_open[sp_sig_nopen].held = 1;
  SP_ATOMIC_STORE(&sp_sig_nopen, sp_sig_nopen + 1, __ATOMIC_RELAXED);
  sp_sig_open_give();
}
/* Is a trap proc open on the running fiber? A proc parked on another fiber
   (a Fiber.yield inside it) leaves this one out of trap context, as CRuby's
   trap context is its fiber's (sp_sched's Mutex#lock check). */
int sp_sig_open_on_fiber(void) {
  if (!SP_ATOMIC_LOAD(&sp_sig_nopen, __ATOMIC_RELAXED)) return 0;
  unsigned long long me = sp_sig_fiber_key(sp_fiber_current);
  int found = 0;
  sp_sig_open_take();
  for (int i = 0; i < sp_sig_nopen && !found; i++) found = sp_sig_open[i].fiber == me;
  sp_sig_open_give();
  return found;
}
/* Is the running fiber in trap context: a trap proc open on it, or made in
   trap context itself (sp_Fiber.trap_ctx, set by sp_Fiber_new)? A fiber made
   inside a trap proc stays in it for good, and passes it to the fibers it
   makes; one made elsewhere and resumed inside the proc is not in it. */
int sp_sig_trap_ctx(void) {
  return (sp_fiber_current && sp_fiber_current->trap_ctx) || sp_sig_open_on_fiber();
}
/* The proc of signal no left, by a return or by a jump (sp_trap_call): the
   signal is unblocked, and the claim given up if the proc holds it. A
   delivery that waited for it while another held the claim runs at the
   next safe point. */
void sp_sig_proc_done(int no) {
  int held = 1;
  unsigned long long me = sp_sig_fiber_key(sp_fiber_current);
  if (SP_ATOMIC_LOAD(&sp_sig_nopen, __ATOMIC_RELAXED)) {
    sp_sig_open_take();
    for (int i = sp_sig_nopen - 1; i >= 0; i--)
      if (sp_sig_open[i].fiber == me && sp_sig_open[i].no == no) {
        held = sp_sig_open[i].held;
        sp_sig_open[i] = sp_sig_open[sp_sig_nopen - 1];
        SP_ATOMIC_STORE(&sp_sig_nopen, sp_sig_nopen - 1, __ATOMIC_RELAXED);
        break;
      }
    sp_sig_open_give();
  }
  sp_sig_unblock(no, 0);
  if (held) sp_sig_proc_left(no);
  else if (SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_ACQUIRE)) sp_sig_left_pending();
}
/* A fiber collected while a trap proc was open on it (parked in the proc,
   never resumed): its entries go. It is not running, so it holds no claim. */
void sp_sig_fiber_gone(sp_Fiber *f) {
  if (!SP_ATOMIC_LOAD(&sp_sig_nopen, __ATOMIC_RELAXED)) return;
  unsigned long long k = sp_sig_fiber_key(f);
  sp_sig_open_take();
  for (int i = sp_sig_nopen - 1; i >= 0; i--)
    if (sp_sig_open[i].fiber == k) {
      int no = sp_sig_open[i].no, held = sp_sig_open[i].held;
      sp_sig_open[i] = sp_sig_open[sp_sig_nopen - 1];
      SP_ATOMIC_STORE(&sp_sig_nopen, sp_sig_nopen - 1, __ATOMIC_RELAXED);
      if (held) sp_sig_proc_left(no);
    }
  sp_sig_open_give();
}
/* A switch from fiber `from` to fiber `to` while trap procs are open
   (sp_fiber_re_switch): from's procs give up their claims, and to's take
   theirs back. A delivery that waited for one of from's runs at the next
   safe point, on to (sp_sig_proc_left). */
void sp_sig_fiber_switch(sp_Fiber *from, sp_Fiber *to) {
  unsigned long long fu = sp_sig_fiber_key(from), tu = sp_sig_fiber_key(to);
  if (fu == tu) return;
  sp_sig_open_take();
  for (int i = 0; i < sp_sig_nopen; i++) {
    sp_sig_open_t *o = &sp_sig_open[i];
    if (o->fiber != fu) continue;
    if (o->held) {
      o->held = 0;
      sp_sig_main_left();
      sp_sig_proc_left(o->no);
      sp_sig_unblock(o->no, 0);
    }
    /* (a delivery left for this proc, which held no claim, runs on to) */
    else if (SP_ATOMIC_LOAD(&sp_sig_pending[o->no], __ATOMIC_ACQUIRE)) sp_sig_left_pending();
  }
  for (int i = 0; i < sp_sig_nopen; i++) {
    sp_sig_open_t *o = &sp_sig_open[i];
    /* (held still: to left it at a switch of the scheduler's) */
    if (o->fiber != tu || o->held) continue;
    int idle = 0;
    o->held = SP_ATOMIC_CAS(&sp_sig_active[o->no], &idle, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
  }
  sp_sig_open_give();
}
static void sp_sig_run_one(int no, sp_Proc *p) {
  sp_sig_block(no);
  sp_sig_open_push(no);
  sp_trap_call(p, no);
  sp_sig_proc_done(no);
}
/* Run the procs of the signals delivered since the last call. Deliveries of
   one signal that arrive before its proc runs are one run, as the kernel
   merges them while the signal is pending. The signal is blocked while its
   proc runs, as it was in the handler, so a second delivery waits for the
   proc instead of nesting on it; sp_trap_call unblocks it when the proc
   leaves by a raise or a throw. */
void sp_sig_run_pending(void) {
  /* Raise SystemStackError before claiming sp_sig_taking / sp_sig_active or
     blocking the signal in sp_sig_run_one: a guard-page fault between those
     steps and setjmp in sp_trap_call would leave the signal blocked and
     sp_sig_active[no] set. */
  sp_stack_ask(4096);
  if (!sp_sig_take_begin()) { sp_gc_poll_run(); return; }
  int here = sp_sig_procs_here();
  if (here) SP_ATOMIC_STORE(&sp_sig_pending_flag, 0, __ATOMIC_RELAXED);
  int dno = 0;
  /* (a thread that is not main leaves a default signal recorded, as it does a
     trapped one: raised here it would end this thread and main ran on) */
  if (sp_sig_default_raiser && here) dno = sp_sig_default_take();
  sp_sig_take_end();
  sp_gc_poll_run();   /* (a collection sp_gc_alloc_nogc asked of this safe point) */
  /* a recorded default SIGINT / SIGTERM first: its raise leaves */
  if (dno) { sp_sig_rest_pending(); sp_sig_default_raiser(dno); }
  if (!here) return;   /* (the flag stays up for main or the trap thread) */
  unsigned drops = SP_ATOMIC_LOAD(&sp_sig_drops, __ATOMIC_ACQUIRE);
  for (int no = 1; no < SP_SIG_MAX; no++) {
    if (sp_sig_dropped[no] && SP_ATOMIC_LOAD(&sp_sig_active[no], __ATOMIC_ACQUIRE)) return;
    if (!SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_RELAXED)) continue;
    /* (its proc is open on this fiber: the delivery waits for it, sp_sig_proc_done) */
    if (sp_sig_open_here(no)) continue;
    if (sp_sig_proc_runs()) return;
#ifdef SP_THREADS
    if (SP_ATOMIC_LOAD(&sp_sig_main_runs, __ATOMIC_SEQ_CST) && sp_Thread_current() == sp_sig_trap_thread) return;
#endif
    /* the proc of this signal runs now: sp_sig_proc_left raises the flag again.
       The depth check sp_trap_call makes first is made here, before the
       claim: its raise would leave the claim held for good. */
    sp_trap_check_depth();
    int idle = 0;
    if (!SP_ATOMIC_CAS(&sp_sig_active[no], &idle, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) continue;
    /* A Process.spawn began on another thread: the signals left wait for it,
       and its sp_sig_hold_end wakes the trap thread. The wake may have come
       while the claim was held, and found it: a hold over by now is
       re-signalled here (sp_sig_proc_left), one still on is left to its end. */
    if (!sp_sig_take_begin()) {
      SP_ATOMIC_STORE(&sp_sig_active[no], 0, __ATOMIC_RELEASE);
      if (SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST)) sp_sig_left_pending(); else sp_sig_proc_left(no);
      return;
    }
    if (sp_sig_drops != drops) {   /* (a lower one that main had claimed is free) */
      drops = sp_sig_drops;
      SP_ATOMIC_STORE(&sp_sig_active[no], 0, __ATOMIC_RELEASE);
      sp_sig_take_end();
      no = 0;
      continue;
    }
    int n = SP_ATOMIC_EXCHANGE(&sp_sig_pending[no], 0, __ATOMIC_ACQUIRE);
    sp_sig_take_end();
    sp_Proc *p = n ? (sp_Proc *)sp_trap_proc[no] : NULL;
    /* (nothing to run: a delivery recorded since the exchange is re-signalled) */
    if (!p) { sp_sig_proc_left(no); continue; }
    sp_sig_run_one(no, p);
    /* a signal its proc sent, this one again or a lower one, runs before what follows, as CRuby looks for the
       lowest one recorded after each proc */
    no = 0;
  }
}
/* Block SIGINT and SIGTERM during the take. A jump out of a handler
   would leave sp_sig_taking at 1 and the next spawn waiting for it. */
static int sp_sig_default_claim(void) {
  sigset_t m, old; sigemptyset(&m); sigaddset(&m, SIGINT); sigaddset(&m, SIGTERM);
#ifdef SP_THREADS
  pthread_sigmask(SIG_BLOCK, &m, &old);
#elif !defined(SP_NO_SIGNALS)
  sigprocmask(SIG_BLOCK, &m, &old);
#endif
  int no = 0;
  if (sp_sig_take_begin()) { no = sp_sig_default_take(); sp_sig_take_end(); }
#ifdef SP_THREADS
  pthread_sigmask(SIG_SETMASK, &old, NULL);
#elif !defined(SP_NO_SIGNALS)
  sigprocmask(SIG_SETMASK, &old, NULL);
#endif
  return no;
}

/* SP_SIG_BLOCKING: raise a default signal recorded before the wait. */
void sp_sig_blocking_raise(void) {
  if (!sp_sig_default_raiser || !sp_sig_procs_here()) return;
  int no = sp_sig_default_claim();
  if (no) sp_sig_default_raiser(no);
}

#ifdef SP_THREADS
/* The exception of sp_sig_default_raise for main waiting in the scheduler. */
void sp_sig_default_exception(const char **cls, const char **msg, void **obj) {
  int no = sp_sig_default_claim();
  if (!no) return;
  if (no == SIGINT) {
    *cls = "Interrupt";
    *msg = sp_exc_no_msg;
  } else {
    *obj = sp_signal_exc_new(sp_box_int(no));
    *cls = "SignalException";
    *msg = "SIGTERM";
  }
}
#endif
/* A wait for a child has answered and its caller has stored $?: the signals
   recorded while it went on run now, as CRuby runs them on the way out of
   its wait (a trap for CHLD, which the child's own end records; a default
   SIGINT, whose raise then leaves $? set). The IO waits call it after
   EINTR (sp_io_trap_left). */
void sp_sig_after_wait(void) {
  if (SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_ACQUIRE)) sp_sig_run_pending();
}
/* The signals that waited for a proc which leaves by a raise, ahead of the rescue, as CRuby runs them. (While main runs
   one proc after another the trap thread may have taken the flag down and left the signal: sp_sig_main_runs.) */
void sp_sig_proc_jumped(void) {
  if (SP_ATOMIC_LOAD(&sp_sig_main_runs, __ATOMIC_SEQ_CST) || SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_ACQUIRE))
    sp_sig_run_pending();
  sp_sig_main_left();
}
void sp_sig_hold_begin(void) {
  SP_ATOMIC_FETCH_ADD(&sp_sig_hold, 1, __ATOMIC_SEQ_CST);
  while (SP_ATOMIC_LOAD(&sp_sig_taking, __ATOMIC_SEQ_CST)) SP_CPU_RELAX();
}
/* Wakes the trap thread, which skipped signals recorded while sp_sig_hold
   was nonzero. */
void sp_sig_hold_end(void) {
  SP_ATOMIC_FETCH_ADD(&sp_sig_hold, -1, __ATOMIC_RELEASE);
#ifdef SP_THREADS
  int wfd = SP_ATOMIC_LOAD(&sp_sig_wake[1], __ATOMIC_ACQUIRE);
  if (wfd >= 0) { char b = 0; ssize_t w = write(wfd, &b, 1); (void)w; }
#endif
}
static int sp_sig_take_held_begin(void) {
  SP_ATOMIC_FETCH_ADD(&sp_sig_taking, 1, __ATOMIC_SEQ_CST);
  if (SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST) == 1) return 1;
  SP_ATOMIC_FETCH_SUB(&sp_sig_taking, 1, __ATOMIC_SEQ_CST);
  return 0;
}
/* Ends the caller's hold on the main thread and runs the signals that waited
   for it right here. Each one is claimed before the hold drops, so the trap
   thread cannot run one beside the caller or after the caller moves on. */
void sp_sig_hold_end_run(void) {
  if (!sp_sig_procs_here() || !sp_sig_take_held_begin()) {
    sp_sig_hold_end();
    return;
  }
  SP_ATOMIC_STORE(&sp_sig_pending_flag, 0, __ATOMIC_RELAXED);
  int dno = sp_sig_default_raiser ? sp_sig_default_take() : 0;
  int busy = sp_sig_proc_runs();   /* (that proc's end runs them) */
  for (int no = 1; !dno && !busy && no < SP_SIG_MAX; no++) {
    int idle = 0;
    if (!SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_RELAXED)) continue;
    if (sp_sig_open_here(no)) continue;
    if (!SP_ATOMIC_CAS(&sp_sig_active[no], &idle, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) continue;
    sp_sig_claimed[no] = 1;
    sp_sig_nclaimed++;
  }
  sp_sig_take_end();
  sp_sig_hold_end();
  sp_gc_poll_run();
  if (dno) { sp_sig_rest_pending(); sp_sig_default_raiser(dno); }
  if (sp_sig_nclaimed && !busy) SP_ATOMIC_STORE(&sp_sig_main_runs, 1, __ATOMIC_SEQ_CST);
  for (int no = 1; sp_sig_nclaimed && no < SP_SIG_MAX; no++) {
    if (!sp_sig_claimed[no]) continue;
    /* (its proc is open on this fiber, reached by a nested call: the claim
       stays for the call that made it) */
    if (sp_sig_open_here(no)) continue;
    if (!sp_trap_has_room()) { sp_sig_claims_drop(); sp_sig_main_left(); sp_trap_check_depth(); return; }
    if (sp_stack_lacks(4096)) { sp_sig_claims_drop(); sp_sig_main_left(); sp_stack_too_deep(); }
    sp_sig_claimed[no] = 0;
    sp_sig_nclaimed--;
    /* (read after the collection above, which could free a proc that another
       thread has just replaced) */
    int n = SP_ATOMIC_EXCHANGE(&sp_sig_pending[no], 0, __ATOMIC_ACQUIRE);
    sp_Proc *p = n ? (sp_Proc *)sp_trap_proc[no] : NULL;
    if (p) sp_sig_run_one(no, p); else sp_sig_proc_left(no);
  }
  if (sp_trap_has_room() && !sp_stack_lacks(4096)) sp_sig_run_pending();
  if (!busy) sp_sig_main_left();
}
/* The child of a fork made while another thread was in sp_process_spawn:
   that spawn is the parent's, and nothing in the child would end its hold. */
void sp_sig_fork_child(void) {
  SP_ATOMIC_STORE(&sp_sig_hold, 0, __ATOMIC_SEQ_CST);
  SP_ATOMIC_STORE(&sp_sig_taking, 0, __ATOMIC_SEQ_CST);
  SP_ATOMIC_STORE(&sp_sig_in_blocking, 0, __ATOMIC_SEQ_CST);
  sp_sig_blocking_cur = NULL;
  if (sp_sig_fork_child_fn) sp_sig_fork_child_fn();
}
/* Is a proc set for a signal (EXIT aside)? A child wait of a program with
   one thread polls while one is, so the proc runs in the wait
   (sp_sched_wait_child_flags). */
int sp_sig_trap_set(void) {
  for (int no = 1; no < SP_SIG_MAX; no++) if (sp_trap_proc[no]) return 1;
  return 0;
}
#ifdef SP_THREADS
/* The threaded runtime's trap thread: parks on the wake pipe the handler
   writes, and runs the procs (sp_sig_thread_dispatch hands a raise out of
   one to the main thread, where CRuby raises it). */
int sp_fd_up(int fd);   /* lib/sp_io.c */
void sp_sched_sleep(double seconds);
static void sp_sig_thread_body(sp_Fiber *f) {
  (void)f;
  sp_sig_trap_thread = sp_Thread_current();
  for (;;) {
    sp_io_wait_fd_readable(sp_sig_wake[0]);
    char buf[64];
    ssize_t n;
    while ((n = SP_SIG_BLOCKING(read(sp_sig_wake[0], buf, sizeof buf))) > 0) {}
    if (n == 0 || (errno != EAGAIN && errno != EINTR)) break;
    sp_sig_thread_dispatch();
  }
  /* C code of the program closed the pipe: the handler sets the flag again,
     and this thread looks at it from time to time */
  SP_ATOMIC_STORE(&sp_sig_wake[1], -1, __ATOMIC_RELEASE);
  sp_sig_wake[0] = -1;
  for (;;) {
    sp_sig_thread_dispatch();
    sp_sched_sleep(0.05);
  }
}
static void sp_sig_thread_start(void) {
  if (sp_sig_thread_started) return;
  int pf[2];
  if (sp_io_make_pipe(pf) != 0) return;
  for (int e = 0; e < 2; e++) { pf[e] = sp_fd_up(pf[e]); int fl = fcntl(pf[e], F_GETFL, 0); if (fl >= 0) fcntl(pf[e], F_SETFL, fl | O_NONBLOCK); }
  sp_sig_wake[0] = pf[0];
  SP_ATOMIC_STORE(&sp_sig_wake[1], pf[1], __ATOMIC_RELEASE);   /* the handler writes it from here on */
  { extern int sp_sched_single_worker(void); SP_ATOMIC_STORE(&sp_sig_flag_main_too, sp_sched_single_worker(), __ATOMIC_RELAXED); }
  sp_sig_thread_started = 1;
  sp_Thread_spawn_internal(sp_Fiber_new(sp_sig_thread_body));
  /* a delivery recorded before the pipe, whose proc has not run yet */
  if (SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_ACQUIRE)) { char b = 0; ssize_t w = write(pf[1], &b, 1); (void)w; }
}
/* #10210: a trap set before the program's first thread runs as the
   single-threaded runtime's does, on the main thread at the safe points and
   the waits (sp_sig_pending_flag), and starts no scheduler. The first thread
   brings up the workers (sp_Thread_spawn_fiber), and from then on the trap
   thread runs them. */
static int sp_sig_trapped;
void sp_sig_threads_began(void) {
  if (sp_sig_trapped) sp_sig_thread_start();
}
/* The child of a fork made after the trap thread started: that thread is
   the parent's and gone with the rest, so a signal is again flagged for the
   main thread's safe points and waits, as before the first thread, and the
   child's first thread starts a trap thread of its own (lib/sp_sched.c,
   sp_sched_fork). */
void sp_sig_fork_child_threads(void) {
  if (!sp_sig_thread_started) return;
  int rfd = sp_sig_wake[0], wfd = sp_sig_wake[1];
  SP_ATOMIC_STORE(&sp_sig_wake[1], -1, __ATOMIC_RELEASE);
  sp_sig_wake[0] = -1;
  if (rfd >= 0) close(rfd);
  if (wfd >= 0) close(wfd);
  sp_sig_thread_started = 0;
  sp_sig_trap_thread = NULL;
  SP_ATOMIC_STORE(&sp_sig_flag_main_too, 0, __ATOMIC_RELAXED);
  for (int no = 1; no < SP_SIG_MAX; no++)
    if (SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_ACQUIRE)) SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
}
#endif
void sp_sig_exit_dispatch(void) {
  sp_Proc *p = (sp_Proc *)sp_trap_proc[0];
  sp_trap_proc[0] = NULL;   /* run once */
  if (p) { sp_int slot = 0; _sp_proc_poly_args[0] = sp_box_int(0); sp_proc_call(p, 1, &slot); }
}
/* What trap returns for a signal at its default, as CRuby: "DEFAULT" for a
   signal CRuby handles itself, nil for PIPE, "SYSTEM_DEFAULT" otherwise. */
static const char *sp_trap_default_name(int no) {
  switch (no) {
  case SIGINT: case SIGHUP: case SIGQUIT: case SIGTERM:
  case SIGALRM: case SIGUSR1: case SIGUSR2: case SIGCHLD:
    return (&("\xff" "DEFAULT")[1]);
  case SIGPIPE:
    return NULL;
  }
  return (&("\xff" "SYSTEM_DEFAULT")[1]);
}
/* trap(sig, nil) ignores the signal and reads back as nil: its state is
   this marker. An "EXIT" command is a proc that raises SystemExit, so
   at_exit runs, and reads back as "EXIT". */
static const char sp_trap_nil_state[] = "";
static const char *const sp_trap_exit_state = (&("\xff" "EXIT")[1]);
static sp_int sp_trap_exit_fn(void *cap, sp_int argc, sp_int *args) {
  (void)cap; (void)argc; (void)args;
  sp_raise_cls("SystemExit", "exit");
  return 0;
}
/* lib/sp_proc.c: a Method's proc, a proc around a C function, and the
   Method a proc was made from (NULL for another proc) */
sp_Proc *sp_proc_of_method(void *m);
sp_Proc *sp_proc_of_cfn(void *fn);
void *sp_proc_bound_method(sp_Proc *p);
/* The default handler of SIGINT and SIGTERM (sp_sig_install_defaults).
   Raised at once only inside a blocking call (SP_SIG_BLOCKING): anywhere
   else the program may be inside malloc, the collector or stdio, whose state
   a raise would leave half-updated (#9222), so the signal is recorded for
   the next safe point (sp_sig_poll_raise, sp_sig_run_pending).
   sp_sig_default_pending has a slot for SIGINT and a slot for SIGTERM
   (sp_sig_default_take). The raise leaves by a jump, so the signal is
   unblocked first (as sp_trap_call does). */
#ifndef SP_NO_SIGNALS
void sp_sig_default_handler(int no) {
  if (!sp_sig_async_ok || SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST)) {
    sp_sig_default_pending[no == SIGTERM] = 1;
    SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
    return;
  }
  sp_sig_async_ok = 0;
  sp_sig_unblock(no, 0);
  sp_sig_default_raise(no);
}
#endif
/* the handler above, once installed, which a "DEFAULT" command puts back */
static void (*sp_sig_default_handler_fn)(int);
void sp_sig_install_defaults(void) {
#ifndef SP_NO_SIGNALS   /* a target with no signals (bare metal): nothing to install, and
                           no handler reference keeps Interrupt / SignalException linked */
  static const int sigs[] = { SIGINT, SIGTERM };
  sp_sig_default_raiser = sp_sig_default_raise;
  sp_sig_default_handler_fn = sp_sig_default_handler;
  for (int i = 0; i < 2; i++) {
    int no = sigs[i];
    if (sp_trap_proc[no] || sp_trap_state[no]) continue;
    /* a signal the process started with ignored (nohup, a job a shell
       runs in the background) stays ignored, as CRuby's does */
    struct sigaction sa;
    if (sigaction(no, NULL, &sa) == 0 && sa.sa_handler == SIG_IGN) continue;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sp_sig_default_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(no, &sa, NULL);
  }
#endif
}
/* the handler of a signal was given as a Method, which reads back as itself */
static unsigned char sp_trap_method_given[SP_SIG_MAX];
/* The default of SIGINT and SIGTERM in a program that starts threads: the
   signal may reach any OS thread of the scheduler, so it is taken as a trap
   is (sp_sig_c_handler records it, and main or the trap thread runs its
   proc), by a proc of the runtime's that raises the Interrupt or the
   SignalException, which lands in the main thread as a trap proc's raise
   does. sp_sig_thr_dflt marks a signal whose proc is that one: it reads back
   as "DEFAULT", and a "DEFAULT" command puts it back. */
static void (*sp_sig_thr_raiser)(int);
int sp_sig_is_thr_dflt(int no) { return sp_sig_thr_dflt[no]; }
/* A trap proc of the program runs, and the other signals wait for its end */
int sp_sig_trap_runs(void) {
  for (int no = 1; no < SP_SIG_MAX; no++)
    if (SP_ATOMIC_LOAD(&sp_sig_active[no], __ATOMIC_ACQUIRE) && !sp_sig_thr_dflt[no]) return 1;
  return 0;
}
/* A delivery of such a signal that no thread has turned into its raise yet */
int sp_sig_dflt_waits(int no) {
  return sp_sig_thr_dflt[no] && (SP_ATOMIC_LOAD(&sp_sig_pending[no], __ATOMIC_ACQUIRE) ||
                                 SP_ATOMIC_LOAD(&sp_sig_active[no], __ATOMIC_ACQUIRE));
}
static sp_int sp_sig_thr_int_fn(void *cap, sp_int argc, sp_int *args) {
  (void)cap; (void)argc; (void)args;
  sp_sig_thr_raiser(SIGINT);
  return 0;
}
static sp_int sp_sig_thr_term_fn(void *cap, sp_int argc, sp_int *args) {
  (void)cap; (void)argc; (void)args;
  sp_sig_thr_raiser(SIGTERM);
  return 0;
}
static void sp_sig_thr_arm(int no) {
  sp_trap_proc[no] = sp_proc_of_cfn(no == SIGINT ? (void *)sp_sig_thr_int_fn : (void *)sp_sig_thr_term_fn);
  sp_sig_thr_dflt[no] = 1;
#ifdef SP_THREADS
  sp_sig_trapped = 1;
  if (sp_sched_threads_started()) sp_sig_thread_start();
#endif
  struct sigaction sa; memset(&sa, 0, sizeof sa);
  sa.sa_handler = sp_sig_c_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
#ifdef SA_ONSTACK
  sa.sa_flags |= SA_ONSTACK;
#endif
  sigaction(no, &sa, NULL);
}
void sp_sig_threads_default(void (*raiser)(int)) {
  static const int sigs[] = { SIGINT, SIGTERM };
  sp_sig_thr_raiser = raiser;
  for (int i = 0; i < 2; i++) {
    int no = sigs[i];
    if (sp_trap_proc[no] || sp_trap_state[no]) continue;
    /* a signal the process started with ignored stays ignored, as CRuby's
       does (sp_sig_install_defaults) */
    struct sigaction o;
    if (sigaction(no, NULL, &o) == 0 && o.sa_handler == SIG_IGN) continue;
    sp_sig_thr_arm(no);
  }
}
sp_RbVal sp_signal_trap(sp_RbVal sig, sp_RbVal handler) {SP_GC_ROOT_RBVAL(sig);SP_GC_ROOT_RBVAL(handler);
  SP_STACK_ASK(4096);   /* (it can start the trap thread) */
  int no = sp_signal_resolve(sig);
  if (no == SIGKILL || no == SIGSTOP)
    sp_raise_cls("Errno::EINVAL",
                 sp_sprintf("Invalid argument - SIG%s", sp_signal_signame(no)));
  /* the previous handler: a stored proc (the Method a Method handler was
     made from) or command string; an untouched signal reads its default
     (sp_trap_default_name), and EXIT nil (#2839) */
  const char *dflt = no == 0 ? NULL : sp_trap_default_name(no);
  sp_Proc *pp = (sp_Proc *)sp_trap_proc[no];
  /* a signal the program has not trapped that the process started with
     ignored (nohup, a job a shell runs in the background) reads "IGNORE",
     as CRuby's does: the runtime left it ignored (sp_sig_install_defaults) */
  const char *untouched = NULL;
  int thr_dflt = no != 0 && pp && sp_sig_thr_dflt[no];
  if (no != 0 && !pp && !sp_trap_state[no]) {
    struct sigaction o;
    if (sigaction(no, NULL, &o) == 0 && o.sa_handler == SIG_IGN) untouched = (&("\xff" "IGNORE")[1]);
  }
  sp_RbVal prev = sp_trap_state[no] == sp_trap_exit_state ? sp_box_str_fresh(sp_trap_exit_state)
                : sp_trap_state[no] == sp_trap_nil_state ? sp_box_nil()
                : thr_dflt ? sp_box_str_fresh(dflt)
                : pp && sp_trap_method_given[no] ? sp_box_obj(sp_proc_bound_method(pp), SP_BUILTIN_METHOD)
                : pp ? sp_box_proc(pp)
                : sp_trap_state[no] ? sp_box_str_fresh(sp_trap_state[no])
                : untouched ? sp_box_str_fresh(untouched)
                : dflt ? sp_box_str_fresh(dflt)
                : sp_box_nil();
  SP_GC_ROOT_RBVAL(prev);
  /* a Method handler runs as its proc; an "EXIT" command as a proc that exits */
  const char *hs0 = sp_rbval_string_bytes(handler);
  int exit_cmd = hs0 && strcmp(hs0, "EXIT") == 0 && no != 0;
  int method_given = handler.tag == SP_TAG_OBJ && handler.cls_id == SP_BUILTIN_METHOD && handler.v.p;
  sp_trap_method_given[no] = (unsigned char)method_given;
  sp_sig_thr_dflt[no] = 0;
  if (method_given) handler = sp_box_proc(sp_proc_of_method(handler.v.p));
  else if (exit_cmd) handler = sp_box_proc(sp_proc_of_cfn((void *)sp_trap_exit_fn));
  if (handler.tag == SP_TAG_OBJ && handler.cls_id == SP_BUILTIN_PROC && handler.v.p) {
    sp_trap_proc[no] = (sp_Proc *)handler.v.p;
    sp_trap_state[no] = exit_cmd ? sp_trap_exit_state : NULL;
    if (no == 0) { static int armed = 0; if (!armed) { armed = 1; atexit(sp_sig_exit_dispatch); } }
    else {
#ifdef SP_THREADS
      sp_sig_trapped = 1;
      if (sp_sched_threads_started()) sp_sig_thread_start();
#endif
      /* the handler only records the delivery (sp_sig_c_handler) */
      struct sigaction sa; memset(&sa, 0, sizeof sa);
      sa.sa_handler = sp_sig_c_handler;
      sigemptyset(&sa.sa_mask);
      sa.sa_flags = SA_RESTART;
#ifdef SA_ONSTACK
      sa.sa_flags |= SA_ONSTACK;
#endif
      sigaction(no, &sa, NULL);
    }
  }
  else {
    int is_nil = handler.tag == SP_TAG_NIL;
    const char *hs = sp_rbval_string_bytes(handler);
    if (!hs) hs = is_nil ? "" : "DEFAULT";
    /* nil, "" , "IGNORE" and "SIG_IGN" ignore the signal */
    int ignore = hs[0] == '\0' || strcmp(hs, "IGNORE") == 0 || strcmp(hs, "SIG_IGN") == 0;
    int sysdef = strcmp(hs, "SYSTEM_DEFAULT") == 0;
    sp_trap_proc[no] = NULL;
    /* SYSTEM_DEFAULT reads back as itself (#2839); it installs SIG_DFL too.
       DEFAULT reads back as the default of the signal (sp_trap_default_name).
       An EXIT string command clears the handler, whose read-back is nil. */
    sp_trap_state[no] = no == 0 ? NULL
                      : is_nil ? sp_trap_nil_state
                      : ignore ? (&("\xff" "IGNORE")[1])
                      : sysdef ? (&("\xff" "SYSTEM_DEFAULT")[1])
                      : dflt;
    if (no != 0) {
      /* DEFAULT on SIGINT or SIGTERM puts back the handler that raises
         Interrupt or SignalException, as an untrapped signal has */
      if (!ignore && !sysdef && (no == SIGINT || no == SIGTERM) && sp_sig_thr_raiser) sp_sig_thr_arm(no);
      else if (!ignore && !sysdef && (no == SIGINT || no == SIGTERM) && sp_sig_default_handler_fn) {
        struct sigaction sa; memset(&sa, 0, sizeof sa);
        sa.sa_handler = sp_sig_default_handler_fn;
        sigemptyset(&sa.sa_mask);
        sigaction(no, &sa, NULL);
      }
      /* DEFAULT on SIGPIPE puts back the handler that does nothing, as the
         program started with it (sp_sigpipe_default); CRuby's does the same */
      else if (!ignore && !sysdef && no == SIGPIPE) { extern void sp_sigpipe_default(void); sp_sigpipe_default(); }
      else signal(no, ignore ? SIG_IGN : SIG_DFL);
    }
  }
  return prev;
}
/* trap(sig) with its block: a signal of no such name raises before a missing block does. */
sp_RbVal sp_signal_trap_block(sp_RbVal sig, sp_Proc *blk) {
  if (!blk) {
    (void)sp_signal_resolve(sig);
    sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  }
  return sp_signal_trap(sig, sp_box_proc(blk));
}
sp_int sp_process_kill1(sp_RbVal sig, sp_int pid) {SP_GC_ROOT_RBVAL(sig);
  int no = sp_signal_resolve(sig);
#if defined(SP_THREADS) && !defined(SP_NO_SIGNALS)
  /* A trapped signal main sends this process: with a trap thread waiting, that thread ran the proc some time after the
     kill had returned. It is sent to main's own thread, which has it before the call returns, and held from the trap
     thread, so its proc runs here. */
  if (pid == (sp_int)getpid() && no > 0 && no < SP_SIG_MAX && sp_trap_proc[no] &&
      (sp_Thread_current() == NULL || sp_Thread_current() == sp_Thread_main())) {
    sp_sig_hold_begin();
    int e = pthread_kill(pthread_self(), no);
    sp_sig_hold_end_run();
    if (e == 0) return 1;
  }
#endif
  if (kill((pid_t)pid, no) != 0) {
    if (errno == ESRCH) sp_raise_cls("Errno::ESRCH", sp_sprintf("No such process - %lld", (long long)pid));
    if (errno == EPERM) sp_raise_cls("Errno::EPERM", sp_sprintf("Operation not permitted - %lld", (long long)pid));
    sp_raise_cls("Errno::EINVAL", "Invalid argument");
  }
  /* a signal sent to this process is handled before kill returns, as in
     CRuby: the kernel delivered it to this thread on the way out */
  if (SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_ACQUIRE)) sp_sig_run_pending();
  return 1;
}
/* These searches can stop at their first hit, so CRuby gives their
   Enumerator no size; neither gsub's nor gsub!'s Enumerator has one. */
sp_bool sp_enum_meth_sizeless(const sp_Enumerator *e) {
  return e->meth && (strcmp(e->meth, "bsearch") == 0 || strcmp(e->meth, "bsearch_index") == 0 ||
                     strcmp(e->meth, "index") == 0 || strcmp(e->meth, "rindex") == 0 ||
                     strcmp(e->meth, "find_index") == 0 || strcmp(e->meth, "find") == 0 ||
                     strcmp(e->meth, "detect") == 0 || strcmp(e->meth, "take_while") == 0 ||
                     strcmp(e->meth, "drop_while") == 0 ||
                     strncmp(e->meth, "gsub(", 5) == 0 || strncmp(e->meth, "gsub!(", 6) == 0);
}
/* whether e walks a beginless Range, directly or through the Enumerators it
   was made over; a reverse_each walks from the end, so there it is an endless
   Range */
static sp_bool sp_enum_over_nobeg(sp_Enumerator *e) {
  for (int depth = 0; e && depth < 64; depth++) {
    sp_RbVal s = e->source;
    if (s.tag != SP_TAG_OBJ || !s.v.p) return FALSE;
    if (e->meth && !strncmp(e->meth, "reverse_each", 12))
      return s.cls_id == SP_BUILTIN_RANGE && ((sp_Range *)s.v.p)->noend && !((sp_Range *)s.v.p)->fe;
    if (s.cls_id == SP_BUILTIN_RANGE) return ((sp_Range *)s.v.p)->nobeg;
    if (s.cls_id != SP_BUILTIN_ENUMERATOR) return FALSE;
    e = (sp_Enumerator *)s.v.p;
  }
  return FALSE;
}
sp_bool sp_enum_raise_size(const sp_Enumerator *e, sp_int *n);   /* lib/sp_poly_cold.c */
sp_RbVal sp_Enumerator_size(sp_Enumerator *e) {SP_GC_ROOT(e);
  if (!e) return sp_box_nil();
  /* the chunk family (chunk, chunk_while, slice_when, slice_before,
     slice_after) answers a Generator-backed Enumerator in CRuby, whose size is
     unknown until it is walked: nil, though the items here are a snapshot */
  if (e->gen_label) return sp_box_nil();
  if (e->size_nil) return sp_box_nil();
  if (SP_UNLIKELY(e->size_own)) {
    if (e->size_own == 1) return sp_enum_own_size(e);
    if (e->size_own == 3) return sp_enum_owner_size(e->size);
    sp_raise_cls("NotImplementedError", "size of an Enumerator over a cycle of an object with a size of its own");
  }
  if (SP_UNLIKELY(e->is_aseq)) {
    extern void sp_aseq_size_nobeg_chk(sp_Enumerator *e);   /* lib/sp_poly_cold.c */
    sp_aseq_size_nobeg_chk(e);
  }
  sp_int length;
  if (sp_enum_raise_size(e, &length)) return sp_box_int(length);
  if (e->is_chain && e->gen) {
    extern sp_RbVal sp_chain_size_of(const sp_Enumerator *e);   /* lib/sp_poly_cold.c */
    return sp_chain_size_of(e);
  }
  if (e->is_product) {
    extern sp_RbVal sp_product_size_of(const sp_Enumerator *e);   /* lib/sp_poly_cold.c */
    return sp_product_size_of(e);
  }
  /* a beginless Range's has no size, nor has one made over it, however deep
     (with_index, each_slice(2).each_cons(2)): its count raises as its walk does */
  if (!sp_enum_meth_sizeless(e) && sp_enum_over_nobeg(e))
    sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (e->gen == sp_enum_direct_generate && ((sp_EnumDirect *)e->gen_cap)->pull == sp_ary_cmb_pull) return sp_ary_cmb_size(e);
  if (e->gen == sp_enum_direct_generate && ((sp_EnumDirect *)e->gen_cap)->pull == sp_ary_cycle_pull) return sp_ary_cycle_size(e);
  { extern sp_bool sp_enum_ewo_size(sp_Enumerator *e, sp_int *n);   /* sp_poly_cold.c */
    sp_int n;
    if (e->gen == sp_enum_direct_generate && sp_enum_ewo_size(e, &n)) return sp_box_int(n);
    extern sp_bool sp_enum_codepoint_size(sp_Enumerator *e, sp_int *n);   /* sp_enum_str.c */
    if (e->gen == sp_enum_direct_generate && sp_enum_codepoint_size(e, &n)) return sp_box_int(n); }
  /* an argless cycle is endless unless there is nothing to repeat */
  if (e->endless) return (e->items && e->items->len > 0) ? sp_box_float(1.0 / 0.0) : sp_box_int(0);
  if (sp_enum_meth_sizeless(e)) return sp_box_nil();
  /* a Float Range's walk (sp_frange_enum_named): its size walks it */
  {
    extern int sp_frange_enum_p(const sp_Enumerator *e);    /* lib/sp_poly_cold.c */
    extern void sp_frange_enum_size_raise(sp_RbVal src);
    if (sp_frange_enum_p(e)) sp_frange_enum_size_raise(e->source);
  }
  { sp_Enumerator *src = sp_enum_named_src(e);
    if (src) return sp_Enumerator_size(src); }
  /* over a String handle, the String's count now */
  if (SP_UNLIKELY(e->live)) return sp_enum_live_size(e);
  /* ...and over an Array, counted from its length now */
  if (SP_UNLIKELY(e->str_tail) && sp_enum_str(e)->has_ary) return sp_box_int(sp_enum_ary_size(e));
  if (e->items) return sp_box_int(e->items->len);
  if (e->size.tag == SP_TAG_OBJ && e->size.cls_id == SP_BUILTIN_PROC) {
    (void)sp_proc_call((sp_Proc *)e->size.v.p, 0, NULL);
    return _sp_proc_poly_ret;
  }
  if (e->size.tag == SP_TAG_NIL && e->gen == sp_enum_direct_generate) {
    extern void sp_aseq_bad_step_size_chk(sp_Enumerator *e);   /* lib/sp_poly_cold.c */
    sp_aseq_bad_step_size_chk(e);
    return sp_enum_derived_size(e);
  }
  return e->size;
}
sp_RbVal sp_Enumerator_size_p(void *e) { return sp_Enumerator_size((sp_Enumerator *)e); }
/* A boxed index search's or substitution's Enumerator (`a.index`,
   `s.gsub!(re)` reached through a branch): its each block picks an index
   or is the replacement, which the generic element walk does not compute,
   so say so rather than answer the receiver. One read straight off its
   call is rewritten to the block form before it gets here. */
/* The blockless collectors' Enumerators: each with a block answers what the
   collector answers (`[1, 2].map.each { |v| v * 10 }` is [10, 20]), which
   the generic walk, answering its receiver, does not compute either. */
static const char *const sp_enum_collector_meths[] = {
  "map", "collect", "flat_map", "collect_concat", "select", "filter", "filter_map",
  "reject", "find", "detect", "find_all", "sort_by", "min_by", "max_by", "minmax_by",
  "group_by", "partition", "sum", "count", "each_with_object", "inject", "reduce",
  "uniq", "chunk_while", "slice_when", "take_while", "drop_while", "tally_by",
  "map!", "collect!", "select!", "filter!", "reject!", "keep_if", "delete_if", "sort_by!",
  NULL };
void sp_enum_index_search_each_raise(void *p) {
  const char *em = ((sp_Enumerator *)p)->meth;
  int coll = 0;
  for (int i = 0; em && sp_enum_collector_meths[i]; i++)
    if (strcmp(em, sp_enum_collector_meths[i]) == 0) { coll = 1; break; }
  if (em && (coll || strcmp(em, "index") == 0 || strcmp(em, "rindex") == 0 || strcmp(em, "find_index") == 0 ||
             strncmp(em, "gsub(", 5) == 0 || strncmp(em, "gsub!(", 6) == 0))
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("spinel: each on a boxed %s Enumerator is not supported", em));
}

/* ---- ENV core (StrStrHash-backed, #2832/#2842) + GC.stat + String#setbyte
   COW -- relocated from spinel_rt.h. All reach only lib-visible helpers
   (sp_StrStrHash_*, sp_str_alloc/_raw, sp_str_check_mutable in sp_alloc.h,
   SP_HEAP_LOCK/UNLOCK, sp_gc_* counters in sp_gc.h). ---- */
#include "sp_hash.h"

/* setenv(3) moves and frees what another thread's getenv(3) reads. The holder
   copies or stores bytes and no more: it allocates nothing from the heap,
   raises nothing and takes no safepoint, so no collection, signal block or
   fork finds the lock held (a fork stops the other workers at a safepoint).
   The stack is touched first: an overflow raises before the lock. */
#ifdef SP_THREADS
static pthread_mutex_t sp_env_mu = PTHREAD_MUTEX_INITIALIZER;
void sp_env_lock(void) { SP_STACK_TOUCH(); sp_mutex_rt_lock(&sp_env_mu); }
void sp_env_unlock(void) { sp_mutex_rt_unlock(&sp_env_mu); }
#else
void sp_env_lock(void) { }
void sp_env_unlock(void) { }
#endif
/* copies s to buf, or to a malloc'd block when it is longer */
static char *sp_env_hold(const char *s, char *buf, size_t cap, size_t *len) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *d = n < cap ? buf : (char *)malloc(n + 1);
  if (!d) sp_oom_die();
  memcpy(d, s, n + 1);
  *len = n;
  return d;
}
static const char *sp_env_read(const char *name, int drop) {
  char buf[512];
  size_t n = 0;
  sp_env_lock();
  char *v = sp_env_hold(getenv(name), buf, sizeof buf, &n);
  if (drop) unsetenv(name);
  sp_env_unlock();
  if (!v) return NULL;
  char *r = sp_str_alloc(n);
  memcpy(r, v, n + 1);
  ((unsigned char *)r)[-1] = SP_STR_MARKER_HEAP_FROZEN;
  if (v != buf) free(v);
  return r;
}
const char *sp_env_get(const char *name) { return sp_env_read(name, 0); }
const char *sp_env_delete(const char *name) { return sp_env_read(name, 1); }
int sp_env_has(const char *name) {
  sp_env_lock();
  int has = getenv(name) != NULL;
  sp_env_unlock();
  return has;
}
int sp_env_put(const char *name, const char *value) {
  sp_env_lock();
  int r = value ? setenv(name, value, 1) : unsetenv(name);
  int e = errno;
  sp_env_unlock();
  errno = e;
  return r;
}
char *sp_env_dup(const char *name) {
  sp_env_lock();
  size_t n;
  char *v = sp_env_hold(getenv(name), NULL, 0, &n);
  sp_env_unlock();
  return v;
}
char **sp_env_snapshot(void) {
  size_t n = 0, bytes = 0;
  sp_env_lock();
  for (; environ && environ[n]; n++) bytes += strlen(environ[n]) + 1;
  char **env = (char **)malloc((n + 1) * sizeof *env + bytes);
  if (!env) sp_oom_die();
  char *at = (char *)(env + n + 1);
  for (size_t i = 0; i < n; i++) {
    size_t len = strlen(environ[i]) + 1;
    env[i] = (char *)memcpy(at, environ[i], len);
    at += len;
  }
  env[n] = NULL;
  sp_env_unlock();
  return env;
}

/* ENV.shift: remove and return the first [key, value] pair, or nil */
sp_RbVal sp_env_shift(void) {
  char buf[512];
  size_t n;
  sp_env_lock();
  char *ent = sp_env_hold(environ ? *environ : NULL, buf, sizeof buf, &n);
  if (!ent) { sp_env_unlock(); return sp_box_nil(); }
  char *eq = strchr(ent, '=');
  if (eq) *eq = 0;
  unsetenv(ent);
  sp_env_unlock();
  const char *k = sp_env_str(ent);
  SP_GC_ROOT_STR(k);
  const char *v = sp_env_str(eq ? eq + 1 : "");
  SP_GC_ROOT_STR(v);
  if (ent != buf) free(ent);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_str_new(k));
  sp_PolyArray_push(a, sp_box_str_new(v));
  return sp_box_poly_array(a);
}
sp_int sp_env_size(void) {
  sp_int n = 0;
  sp_env_lock();
  for (char **e = environ; e && *e; e++) n++;
  sp_env_unlock();
  return n;
}
/* A snapshot of the environment as a StrStr hash: ENV's enumeration surface
   (keys/each/select/count{...}/inspect/...) is desugared onto it, so the
   whole Hash machinery serves it (#2742). */
sp_StrStrHash *sp_env_to_h(void) {
  char **env = sp_env_snapshot();
  sp_StrStrHash *h = sp_StrStrHash_new();
  SP_GC_ROOT(h);
  for (char **e = env; *e; e++) {
    const char *eq = strchr(*e, '=');
    if (!eq) continue;
    /* copy the VALUE first and root it: the key below is a fresh unreachable
       heap string until the set, and the value copy may GC (#2842 -- a large
       environment collected mid-loop and swept the just-built key) */
    const char *v = sp_env_str(eq + 1);
    SP_GC_ROOT_STR(v);
    size_t kl = (size_t)(eq - *e);
    char *k = sp_str_alloc_raw(kl + 1);
    memcpy(k, *e, kl); k[kl] = 0;
    sp_StrStrHash_set_e(h, k, sp_String_new_shared(v));
  }
  free(env);
  return h;
}
/* ENV mutators (#2832). Each returns the fresh snapshot so the expression
   value renders like ENV does. */
/* ENV itself as a value (a parameter defaulting to ENV, a local holding
   it): the snapshot a store into which keeps a frozen copy of the String,
   as ENV does (sp_StrStrHash_set_e reads the snapshot's finalizer), where
   a String Hash holds the String itself */
sp_StrStrHash *sp_env_value(void) {
  sp_StrStrHash *h = sp_env_to_h();
  sp_StrStrHash_mark_env(h);
  return h;
}
/* A store, a delete or a clear on the snapshot a boxed ENV is read through
   (sp_env_box_read, marked by sp_StrStrHash_mark_env) goes on to the
   environment, as ENV's own does (lib/sp_hash.c calls these). v NULL unsets. */
void sp_env_write_through(const char *k, const char *v) {
  sp_env_chk(k, 0);
  sp_env_put(k, v ? sp_env_chk(v, 1) : NULL);
}
sp_StrStrHash *sp_env_clear(void);
void sp_env_clear_through(void) { (void)sp_env_clear(); }
sp_StrStrHash *sp_env_clear(void) {
  sp_env_lock();
  for (;;) {   /* environ shifts under unsetenv: restart until empty */
    char **e = environ;
    if (!e || !*e) break;
    const char *eq = strchr(*e, '=');
    size_t n = eq ? (size_t)(eq - *e) : strlen(*e);
    char k[512];
    if (n >= sizeof k) n = sizeof k - 1;
    memcpy(k, *e, n); k[n] = 0;
    unsetenv(k);
  }
  sp_env_unlock();
  return sp_env_to_h();
}
/* ENV.update/merge!/replace with a string-pair hash. The pairs are stored
   in order, so the ones before a name or value CRuby rejects stay set;
   replace then deletes every variable the hash does not name, as
   sp_env_update_v does. */
sp_StrStrHash *sp_env_update_h(sp_StrStrHash *h, int replace) {
  if (h) {
    SP_GC_ROOT(h);
    for (sp_int i = 0; i < SP_HLEN(h); i++) {
      const char *v = sp_StrStrHash_get(h, h->order[i]);
      sp_env_chk(h->order[i], 0);
      sp_env_put(h->order[i], v ? sp_env_chk(v, 1) : NULL);
    }
  }
  sp_StrStrHash *env = sp_env_to_h();
  if (replace) {
    SP_GC_ROOT(env);
    for (sp_int i = 0; i < SP_HLEN(env); i++)
      if (!h || !sp_StrStrHash_has_key(h, env->order[i])) sp_env_put(env->order[i], NULL);
    env = sp_env_to_h();
  }
  return env;
}
/* Keys are spinel rodata literals (SPL: 0xff marker prefix) so the str-hash
   header cache's s[-1] read is in-bounds -- a bare C literal here would
   overread (and could alias a heap marker on some rodata layouts). */
sp_StrIntHash *sp_gc_stat(void) {
  /* Count objects before allocating the result. */
  long long live_objs = sp_gc_live_objects();
  sp_StrIntHash *stats = sp_StrIntHash_new();
  SP_GC_ROOT(stats);
  sp_StrIntHash_set(stats, SPL("bytes"), (sp_int)SP_GC_CTR_GET(sp_gc_bytes));
  sp_StrIntHash_set(stats, SPL("heap_live_slots"), (sp_int)live_objs);
  sp_StrIntHash_set(stats, SPL("total_allocated_objects"), (sp_int)sp_gc_total_allocated_objects());
  sp_StrIntHash_set(stats, SPL("old_bytes"), (sp_int)sp_gc_old_bytes);
  sp_StrIntHash_set(stats, SPL("threshold"), (sp_int)sp_gc_threshold);
  sp_StrIntHash_set(stats, SPL("cycle"), (sp_int)sp_gc_cycle);
  sp_StrIntHash_set(stats, SPL("full_runs"), (sp_int)sp_gc_full_runs);
  /* CRuby's names for the two kinds (GC.start(full_mark: false) asks for a minor one) */
  sp_StrIntHash_set(stats, SPL("minor_gc_count"), (sp_int)(sp_gc_cycle - sp_gc_full_runs));
  sp_StrIntHash_set(stats, SPL("major_gc_count"), (sp_int)sp_gc_full_runs);
  sp_StrIntHash_set(stats, SPL("retired_bytes"), (sp_int)sp_fd_retired_held());
  sp_StrIntHash_set(stats, SPL("remembered"), (sp_int)sp_gc_nremembered);
  sp_StrIntHash_set(stats, SPL("remembered_peak"), (sp_int)sp_gc_rem_peak);
  return stats;
}
/* String#setbyte over value-semantics strings: copy-on-write (a literal's
   bytes are static storage). The caller re-binds an lvalue receiver. */
const char *sp_str_setbyte_cow(const char *s, sp_int i, sp_int v) {SP_GC_ROOT_STR(s);
  if (!s) s = "";
  /* an explicitly frozen string (or a frozen-string-literal file's literal,
     both carry the 0xf1 marker) still raises; a HEAP string mutates in
     place so aliases observe the write (CRuby identity semantics); only a
     plain literal -- static storage, marker 0xff -- copies (#2029). */
  sp_str_check_mutable(s);
  /* NUL-safe stored length: strlen would stop at the first NUL byte, making
     every setbyte on a NUL-prefixed buffer (e.g. Array.new(n, 0).pack("C*"))
     raise IndexError. */
  sp_int n = (sp_int)sp_str_byte_len(s);
  sp_int i0 = i;
  if (i < 0) i += n;
  if (i < 0 || i >= n) {
    sp_raise_cls("IndexError", sp_sprintf("index %lld out of string", (long long)i0));
    return s;
  }
  {
    unsigned char m = ((const unsigned char *)s)[-1];
    if (m == SP_STR_MARKER_HEAP || m == SP_STR_MARKER_PAYLOAD) {
      sp_str_hdr *h = ((sp_str_hdr *)(s - 1)) - 1;
      ((char *)s)[i] = (char)(v & 0xff);
      sp_str_hash_word_store(h, 0);  /* invalidate cached key hash */
      /* clear the 7-bit answer and invalidate cached char count/validity
         (an invalid byte changes both) */
      if (m == SP_STR_MARKER_PAYLOAD) {
        sp_str_fd_publish_flags(h, 0);
      } else {
        sp_str_hdr_size_and(h, ~SP_STR_SIZE_ASCII7);
        sp_String *owner = sp_str_encoding_owner(s);
        if (owner) sp_str_set_valid_nonascii(owner, 0);
        sp_str_fe_mut_bump();
      }
      sp_str_lcache_drop_only(s);
      return s;
    }
  }
  char *r = sp_str_alloc((size_t)n);
  memcpy(r, s, (size_t)n);
  r[n] = 0;
  r[i] = (char)(v & 0xff);
  return r;
}

/* ---- Range#include?/#cover? + Range#to_s -- relocated from spinel_rt.h.
   0 optcarrot uses; reach only sp_range.h's inline core + sp_sprintf
   (resolved at final link against the generated TU). ---- */
#include "sp_range.h"

/* The caller has checked the boxed Range kind and its non-NULL payload. */
sp_RbVal sp_range_dup(sp_RbVal v, int keep_frozen) {
  switch (v.cls_id) {
    case SP_BUILTIN_RANGE: {
      sp_Range r = *(sp_Range *)v.v.p;
      if (!keep_frozen) r.unfrozen = 1;
      return sp_box_range(r);
    }
    case SP_BUILTIN_FLOAT_RANGE: {
      sp_FloatRange r = *(sp_FloatRange *)v.v.p;
      if (!keep_frozen) r.unfrozen = 1;
      return sp_box_frange(r);
    }
    case SP_BUILTIN_STR_RANGE: {
      sp_StrRange r = *(sp_StrRange *)v.v.p;   /* the handles as kept: a copy shares the endpoints */
      if (!keep_frozen) r.unfrozen = 1;
      return sp_box_srange(r);
    }
  }
  return v;
}
void sp_range_freeze(sp_RbVal v) {
  switch (v.cls_id) {
    case SP_BUILTIN_RANGE: ((sp_Range *)v.v.p)->unfrozen = 0; break;
    case SP_BUILTIN_FLOAT_RANGE: ((sp_FloatRange *)v.v.p)->unfrozen = 0; break;
    case SP_BUILTIN_STR_RANGE: ((sp_StrRange *)v.v.p)->unfrozen = 0; break;
  }
}
sp_bool sp_range_frozen(sp_RbVal v) {
  /* (an instance of a program's subclass of Range is frozen by its header
     bit, as any object of the program's is) */
  if (sp_gc_is_frozen(v.v.p)) return TRUE;
  switch (v.cls_id) {
    case SP_BUILTIN_RANGE: return !((sp_Range *)v.v.p)->unfrozen;
    case SP_BUILTIN_FLOAT_RANGE: return !((sp_FloatRange *)v.v.p)->unfrozen;
    case SP_BUILTIN_STR_RANGE: return !((sp_StrRange *)v.v.p)->unfrozen;
    case SP_BUILTIN_TIME_RANGE: return !((sp_TimeRange *)v.v.p)->unfrozen;
    case SP_BUILTIN_OBJ_RANGE: return !((sp_ObjRange *)v.v.p)->unfrozen;
  }
  return TRUE;
}

/* Range.allocate: a Range that has no ends yet, `nil..nil` until its
   initialize gives it them (sp_range_initialize_poly), and not frozen. */
sp_RbVal sp_range_allocate(void) {
  sp_Range v = sp_range_new_o(sp_oint_nil(), sp_oint_nil(), 0);
  v.unfrozen = 1;
  return sp_box_range(v);
}

/* ---- a Range subclass instance's Range (sp_RangeSub, sp_alloc.h) ---- */
void sp_RangeSub_init_embedded(sp_RangeSub *r) {
  memset(r, 0, sizeof *r);
  r->u.i = sp_range_new_o(sp_oint_nil(), sp_oint_nil(), 0);
  r->u.i.unfrozen = 1;
  r->kind = SP_BUILTIN_RANGE;
}
/* the ends its kind keeps on the heap */
void sp_RangeSub_scan(void *p) {
  sp_RangeSub *r = (sp_RangeSub *)p;
  switch (r->kind) {
    case SP_BUILTIN_STR_RANGE: sp_gc_mark(r->u.s.first); sp_gc_mark(r->u.s.last); break;
    case SP_BUILTIN_TIME_RANGE:
      if (r->u.t.first) sp_gc_mark(r->u.t.first);
      if (r->u.t.last) sp_gc_mark(r->u.t.last);
      break;
    case SP_BUILTIN_OBJ_RANGE:
      sp_mark_rbval(r->u.o.first); sp_mark_rbval(r->u.o.last);
      if (r->u.o.wbuf) sp_gc_mark(r->u.o.wbuf);
      sp_mark_rbval(r->u.o.wcur);
      break;
    default: break;
  }
}
/* The id an instance is boxed under: its Range's kind (sp_box_obj). Its
   class is read back off its own scan (sp_bsub_cls_fn). A box made before
   its initialize says the Integer Range `nil..nil` it starts as, and goes on
   saying so: sp_rangesub_set keeps such an instance an Integer Range. */
int sp_rangesub_kind(void *p) {
  sp_RangeSub *r = (sp_RangeSub *)p;
  if (!r) return SP_BUILTIN_RANGE;
  if (!(r->set & SP_RANGESUB_SET)) r->set |= SP_RANGESUB_BOXED;
  return (int)r->kind;
}
/* The instance's Range as a Range of no subclass: a copy of its ends. */
sp_RbVal sp_rangesub_plain(void *p) {
  sp_RangeSub *r = (sp_RangeSub *)p;
  if (!r) return sp_box_nil();
  SP_GC_ROOT(r);
  switch ((int)r->kind) {
    case SP_BUILTIN_FLOAT_RANGE: return sp_box_frange(r->u.f);
    case SP_BUILTIN_STR_RANGE: return sp_box_srange(r->u.s);
    case SP_BUILTIN_TIME_RANGE: return sp_box_trange(sp_trange_new(r->u.t.first, r->u.t.last, r->u.t.excl));
    case SP_BUILTIN_OBJ_RANGE: return sp_box_orange(sp_orange_new(r->u.o.first, r->u.o.last, r->u.o.excl));
    default: return sp_box_range(r->u.i);
  }
}
/* Range#initialize on the instance: the ends of rng, a boxed Range the call
   built from its arguments, become its own. A second call is CRuby's
   NameError, one on a frozen instance its FrozenError. */
const char *sp_frozen_what(sp_RbVal v, const char *what);
void *sp_rangesub_set(void *p, sp_RbVal rng) {
  sp_RangeSub *r = (sp_RangeSub *)p;
  if (sp_gc_is_frozen(p)) {
    SP_GC_ROOT(p);
    sp_RbVal self = sp_box_obj(p, SP_BUILTIN_RANGE_SUB);
    const char *what = sp_frozen_what(self, &("\xff" "can't modify frozen Range")[1]);
    SP_GC_ROOT_STR(what);
    const char *ins = sp_poly_inspect_fn ? sp_poly_inspect_fn(self) : "";
    SP_GC_ROOT_STR(ins);
    sp_raise_cls("FrozenError", sp_str_concat3(what, &("\xff" ": ")[1], ins));
  }
  if (r->set & SP_RANGESUB_SET) sp_raise_cls("NameError", "'initialize' called twice");
  if (rng.tag != SP_TAG_OBJ || !rng.v.p) return p;
  /* a box of it made before this says an Integer Range, and the kind is the
     box's to say, not the object's: ends of another kind cannot reach it */
  if ((r->set & SP_RANGESUB_BOXED) && rng.cls_id != SP_BUILTIN_RANGE)
    sp_raise_cls("NotImplementedError",
                 "Range#initialize with ends that are not Integers, on a Range a value already holds, is not supported by spinel");
  switch (rng.cls_id) {
    case SP_BUILTIN_RANGE: r->u.i = *(sp_Range *)rng.v.p; r->u.i.unfrozen = 1; break;
    case SP_BUILTIN_FLOAT_RANGE: r->u.f = *(sp_FloatRange *)rng.v.p; r->u.f.unfrozen = 1; break;
    case SP_BUILTIN_STR_RANGE: r->u.s = *(sp_StrRange *)rng.v.p; r->u.s.unfrozen = 1; break;
    case SP_BUILTIN_TIME_RANGE: r->u.t = *(sp_TimeRange *)rng.v.p; r->u.t.unfrozen = 1; break;
    case SP_BUILTIN_OBJ_RANGE: r->u.o = *(sp_ObjRange *)rng.v.p; r->u.o.unfrozen = 1; break;
    default: return p;
  }
  r->kind = rng.cls_id;
  r->set |= SP_RANGESUB_SET;
  sp_gc_wb(p);   /* (the ends an old instance now holds) */
  return p;
}
/* dup / clone: the ends are shared, as a Range's copy shares them; the copy
   is frozen as its mode says (1: as the receiver is, 3: frozen, else not) */
void sp_rangesub_set_frozen(sp_RangeSub *d, int fz) {
  switch (d->kind) {
    case SP_BUILTIN_RANGE: d->u.i.unfrozen = !fz; break;
    case SP_BUILTIN_FLOAT_RANGE: d->u.f.unfrozen = !fz; break;
    case SP_BUILTIN_STR_RANGE: d->u.s.unfrozen = !fz; break;
    case SP_BUILTIN_TIME_RANGE: d->u.t.unfrozen = !fz; break;
    case SP_BUILTIN_OBJ_RANGE: d->u.o.unfrozen = !fz; break;
    default: break;
  }
  if (fz) ((sp_gc_hdr *)((char *)d - sizeof(sp_gc_hdr)))->frozen = 1;
}
void sp_rangesub_copy(sp_RangeSub *d, const sp_RangeSub *o, int mode) {
  *d = *o;
  if (d->kind == SP_BUILTIN_OBJ_RANGE) { d->u.o.wbuf = NULL; d->u.o.wcur = sp_box_nil(); d->u.o.wnext = 0; d->u.o.wdone = 0; }
  sp_rangesub_set_frozen(d, mode == 1 ? sp_gc_is_frozen((void *)o) : mode == 3);
}

/* `Range#include?`/`#cover?` on the boxed (SP_TAG_OBJ cls_id
   SP_BUILTIN_RANGE) Range value. The direct sp_Range typed path
   inlines this same check via compile_range_method_expr; poly-recv
   dispatch needs the wrapper so the cls_id arm in
   emit_poly_builtin_dispatch can land on a single C expression. An
   exclusive range stops one short of `last`, so the upper bound is
   `last - excl` (excl is 0 or 1). */
sp_bool sp_range_include(sp_Range *r, sp_int x){SP_GC_ROOT(r);
  /* a beginless/endless side (nobeg/noend) clamps one side open */
  if (r->nobeg || r->noend) {
    if (r->nobeg == 0 && x < r->first) return 0;
    if (r->noend == 0 && (r->excl ? x >= r->last : x > r->last)) return 0;
    return 1;
  }
  /* a Float end: an Integer is in it when the walk reaches it */
  if (r->fe) return x >= r->first && (r->excl ? x < r->last : x <= r->last);
  /* a plain (step 1) range compares x against its bounds directly: its
     count overflows the word for a span past 2**63 ((-2**63..0) has
     2**63 + 1 members), and the empty-range test read that as empty */
  if (r->step == 0 || r->step == 1) return x >= r->first && (r->excl ? x < r->last : x <= r->last);
  if(sp_range_count(*r)<=0)return FALSE;
  sp_oint lo=sp_range_min_v(*r),hi=sp_range_max_v(*r);
  return !lo.nil && !hi.nil && lo.v<=x && x<=hi.v;
}
/* A Float is compared against the bounds as a Float, never truncated: 2.5 is
   not in 1..2. The sentinels leave their side open, as in sp_range_include. */
sp_bool sp_range_cover_f(sp_Range *r, sp_float x){
  if (x != x) return 0;   /* NaN is in no range */
  /* an Integer bound against x exactly (#7505): a double past 2^53 rounds */
  if (r->nobeg == 0 && sp_int_flt_cmp(r->first, x) > 0) return 0;
  if (r->fe) return r->fe==2?x<r->fend:x<=r->fend;
  if (r->noend) return 1;
  int c = sp_int_flt_cmp(r->last, x);
  return r->excl ? c > 0 : c >= 0;}
sp_Range sp_range_new_fend(sp_int f, sp_float e, sp_int x) {
  sp_Range r = sp_range_new(f, 0, 0);
  r.fend = e; r.fe = x ? 2 : 1;
  if (e == HUGE_VAL) { r.last = SP_RANGE_NO_END; r.noend = 1; return r; }
  sp_float fl = floor(e);
  if (e != e) sp_raise_cls("ArgumentError", "bad value for range");   /* NaN compares with nothing */
  const sp_float lo_lim = (sp_float)INTPTR_MIN;          /* exact -2^(W-1) */
  const sp_float hi_lim = -lo_lim;                       /* exact +2^(W-1) */
  if (fl >= hi_lim) { r.last = INTPTR_MAX; return r; }   /* past sp_int: no end to walk to */
  if (fl < lo_lim) { r.last = f; r.excl = 1; return r; }
  r.last = (sp_int)fl;
  if (x && fl == e) r.excl = 1;                         /* 1...3.0 stops before 3 */
  return r;
}
/* Range#max of an Integer range whose end is a Float (and not empty): an
   excluded Float end has no greatest member, as CRuby says; an included
   one is the maximum, a Float an Integer slot cannot hold. */
void sp_range_fend_unsupported(const char *m) {
  sp_raise_cls("NotImplementedError", sp_sprintf("%s: this Range's end is a Float, which spinel answers here only in Integers", m));
}
void sp_range_fend_max_raise(sp_Range r) {
  if (r.fe == 2) sp_raise_cls("TypeError", "cannot exclude non Integer end value");
  sp_raise_cls("NotImplementedError", "Range#max: this Range's end is a Float, which spinel reads here as an Integer");
}
/* Render a Range for a RangeError message ("-10..1", "1...3", "-10..", "..2"). */
/* Range#inspect: as #to_s, except that a range with NO bound at either end
   names them -- CRuby prints "nil..nil", not ".." (#3670). */
const char *sp_range_inspect(sp_Range r) {
  if (r.nobeg && r.noend)
    return r.excl ? (&("\xff" "nil...nil")[1]) : (&("\xff" "nil..nil")[1]);
  return sp_range_str_raw(r);
}
/* Range#to_s by the bounds' own digits (sp_range_str asks a reopened
   Integer#to_s first); also the text of a RangeError, which CRuby writes
   by inspect */
const char *sp_range_str_raw(sp_Range r) {
  if (r.fe) {
    const char *dots = r.fe == 2 ? "..." : "..";
    return r.nobeg ? sp_sprintf("%s%s", dots, sp_float_to_s(r.fend))
                   : sp_sprintf("%lld%s%s", (long long)r.first, dots, sp_float_to_s(r.fend));
  }
  const char *dots = r.excl ? "..." : "..";
  /* (a marked literal: a caller may read its byte length) */
  if (r.nobeg && r.noend) return r.excl ? SPL("...") : SPL("..");
  if (r.nobeg) return sp_sprintf("%s%lld", dots, (long long)r.last);
  if (r.noend)  return sp_sprintf("%lld%s", (long long)r.first, dots);
  return sp_sprintf("%lld%s%lld", (long long)r.first, dots, (long long)r.last);
}

/* ---- Integer leaf ops (chr/digits/bit_length/bit_range/to_s_base/opt
   variants/pow) -- relocated from spinel_rt.h. All reach only lib-visible
   helpers (sp_str_alloc_raw/sp_str_set_len/sp_int_to_s in sp_alloc.h,
   sp_utf8_encode in sp_str.h, the overflow_p trio now also in sp_alloc.h).
   ---- */

/* Integer#chr: a single byte; CRuby raises RangeError outside 0..255.
   A byte above 7-bit is BINARY, as CRuby's is (`200.chr.encoding` is
   ASCII-8BIT; only 0..127 come back on the text side). The tag is what makes
   the byte comparable to other bytes: without it, a string built from `chr`
   and one read back from a file held the same bytes and answered `==` false,
   because equal bytes are equal strings only when the encodings are (the
   rule sp_str_eq implements). Found round-tripping every byte value through
   the zlib package. */
const char*sp_int_chr(sp_int n){
  if(n<0||n>255)sp_raise_cls("RangeError",sp_sprintf("%lld out of char range",(long long)n));
  if(n>=0x80)return sp_bin_char((unsigned char)n);
  return sp_plain_char((unsigned char)n);
}
/* Integer#chr(Encoding::UTF_8): encode the codepoint as UTF-8 (1-4 bytes).
   CRuby raises RangeError for a negative/too-large codepoint and for the
   surrogate range, which UTF-8 cannot carry. */
const char*sp_int_chr_utf8(sp_int n){
  if(n<0||n>0x10FFFF)sp_raise_cls("RangeError",sp_sprintf("%lld out of char range",(long long)n));
  if(n>=0xD800&&n<=0xDFFF)sp_raise_cls("RangeError",sp_sprintf("invalid codepoint 0x%llX in UTF-8",(long long)n));
  char*s=sp_str_alloc_raw(5);char*p=s;
  if(n<0x80){*p++=(char)n;}
  else if(n<0x800){*p++=(char)(0xC0|(n>>6));*p++=(char)(0x80|(n&0x3F));}
  else if(n<0x10000){*p++=(char)(0xE0|(n>>12));*p++=(char)(0x80|((n>>6)&0x3F));*p++=(char)(0x80|(n&0x3F));}
  else{*p++=(char)(0xF0|(n>>18));*p++=(char)(0x80|((n>>12)&0x3F));*p++=(char)(0x80|((n>>6)&0x3F));*p++=(char)(0x80|(n&0x3F));}
  *p=0;sp_str_set_len(s,(size_t)(p-s));return s;
}
/* Integer#chr(Encoding::US_ASCII) and chr(Encoding::BINARY): one byte, 7-bit
   for US-ASCII. A code past the encoding's range is CRuby's RangeError: out
   of char range beyond 32 bits, an invalid codepoint of the encoding below.
   BINARY asks for bytes, so every byte of it is BINARY, 0..127 too, as
   "A".b is; US-ASCII is the text side. */
static void sp_int_chr_byte_check(sp_int n,sp_int max,const char*en){
  if(n<0||(int64_t)n>0xFFFFFFFFLL)sp_raise_cls("RangeError",sp_sprintf("%lld out of char range",(long long)n));
  if(n>max)sp_raise_cls("RangeError",sp_sprintf("invalid codepoint 0x%llX in %s",(long long)n,en));
}
const char*sp_int_chr_ascii(sp_int n){sp_int_chr_byte_check(n,127,"US-ASCII");return sp_plain_char((unsigned char)n);}
const char*sp_int_chr_binary(sp_int n){sp_int_chr_byte_check(n,255,"ASCII-8BIT");return sp_bin_char((unsigned char)n);}
const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
/* Integer#chr(enc) with an encoding known only at run time (an Encoding
   or a name, resolved as Encoding.find does: an unknown name is its
   ArgumentError). Spinel's Strings are UTF-8 or ASCII-8BIT, so another
   encoding has no String to answer. */
sp_int sp_int_chr_code(sp_int n) {
  /* Ruby validates the integer before calling the name's to_str. */
  if (sp_int_bit_length(n) > 62) sp_raise_cls("RangeError", "bignum out of char range");
  if (n < 0 || (int64_t)n > 0xFFFFFFFFLL)
    sp_raise_cls("RangeError", sp_sprintf("%lld out of char range", (long long)n));
  return n;
}
const char *sp_int_chr_enc(sp_int n, sp_RbVal enc) {
  return sp_int_chr_encode(sp_int_chr_code(n), enc);
}
const char *sp_int_chr_encode(sp_int n, sp_RbVal enc) {
  if (enc.tag != SP_TAG_ENCODING && !sp_rbval_is_string(enc)) {
    SP_GC_ROOT_RBVAL(enc);
    const char *name = sp_poly_arg_str_chk_slow(enc);
    SP_GC_ROOT(name);
    enc = sp_box_str_new(name);
  }
  sp_RbVal e=sp_encoding_find(enc);
  /* Encoding.find("internal") is nil without a default internal encoding. */
  if (e.tag == SP_TAG_NIL) return sp_int_chr_binary(n);
  const char*en=e.v.s;
  if(!strcmp(en,"UTF-8"))return sp_int_chr_utf8(n);
  if(!strcmp(en,"ASCII-8BIT"))return sp_int_chr_binary(n);
  if(!strcmp(en,"US-ASCII"))return sp_int_chr_ascii(n);
  sp_raise_cls("NotImplementedError",sp_sprintf("Integer#chr to %s: spinel's Strings are UTF-8 or ASCII-8BIT",en));
  return NULL;
}
/* Issue #882: `"hello" << 33` should append the character with
   that codepoint, not the decimal digits. UTF-8 encode (1..4 bytes)
   and return a NUL-terminated string. */
const char *sp_int_codepoint_to_str(sp_int n) {
  /* String#<< / #concat with an out-of-range codepoint raises RangeError,
     matching CRuby ("N out of char range"), and so does a surrogate, which
     UTF-8 cannot carry (sp_int_chr_utf8's words) */
  if (n < 0 || n > 0x10FFFF) sp_raise_cls("RangeError", sp_sprintf("%lld out of char range", (long long)n));
  if (n >= 0xD800 && n <= 0xDFFF) sp_raise_cls("RangeError", sp_sprintf("invalid codepoint 0x%llX in UTF-8", (long long)n));
  /* An ASCII codepoint is its own byte: hand back the static one-byte
     String Integer#chr uses rather than allocate one per `s << 65` (the
     caller only copies the byte into the receiver). */
  if (n < 0x80) return sp_plain_char((unsigned char)n);
  char *s = sp_str_alloc_raw(5);
  int len = sp_utf8_encode((uint32_t)n, s);
  s[len] = 0;
  sp_str_set_len(s, (size_t)len);  /* byte_len must be the encoded length, not the alloc */
  return s;
}
/* The same appended to `recv`: a BINARY receiver takes the Integer as one
   byte, 0..255, and raises RangeError past it, as CRuby's ASCII-8BIT String
   does; `"".b << 231` is [231], not the UTF-8 [195, 167] (#5538). */
const char *sp_int_codepoint_to_str_in(const char *recv, sp_int n) {
  if (recv && sp_str_is_binary(recv)) {
    if (n < 0 || n > 255) sp_raise_cls("RangeError", sp_sprintf("%lld out of char range", (long long)n));
    return sp_bin_char((unsigned char)n);
  }
  return sp_int_codepoint_to_str(n);
}
/* sp_IntArray lives in sp_array.h (hot core inline) + lib/sp_array.c
   (cold ops). The Integer methods that happen to build an IntArray stay
   here; they call the inline sp_IntArray_new / _push from sp_array.h. */
sp_IntArray *sp_int_digits(sp_int n, sp_int base) {
  /* the receiver is checked before the radix, as CRuby does */
  if (n < 0) sp_raise_cls("Math::DomainError", "out of domain");
  if (base < 0) sp_raise_cls("ArgumentError", "negative radix");
  if (base < 2) sp_raise_cls("ArgumentError", sp_sprintf("invalid radix %lld", (long long)base));
  sp_int tmp[64];
  sp_int cnt = 0;
  if (n == 0) {
    tmp[cnt++] = 0;
  } else {
    uint64_t u = (uint64_t)n;
    uint64_t ub = (uint64_t)base;
    if ((ub & (ub - 1)) == 0) {
      unsigned shift = (unsigned)(63 - SP_CLZ64(ub));
      uint64_t mask = ub - 1;
      while (u > 0) { tmp[cnt++] = (sp_int)(u & mask); u >>= shift; }
    } else {
      while (u > 0) { tmp[cnt++] = (sp_int)(u % ub); u /= ub; }
    }
  }
  sp_IntArray *a = sp_IntArray_new_cap(cnt);
  memcpy(a->data, tmp, sizeof(sp_int) * (size_t)cnt);
  a->len = cnt;
  return a;
}
/* Integer#bit_length: bits in the two's-complement representation excluding
   the sign bit (a negative n counts the bits of ~n). */
sp_int sp_int_bit_length(sp_int n) {
  uint64_t ux = n < 0 ? ~(uint64_t)n : (uint64_t)n;
  return ux ? (sp_int)(64 - SP_CLZ64(ux)) : 0;
}
sp_int sp_int_bit_range(sp_int n, sp_int start, sp_int len) {
  sp_int shifted;
  const sp_int w = (sp_int)(sizeof(sp_int) * 8);
  if (start >= 0) shifted = (start >= w) ? (n < 0 ? -1 : 0) : (n >> start);
  else { sp_int s = -start; shifted = (s >= w) ? 0 : (sp_int)((uintptr_t)n << s); }
  uint64_t mask = (len <= 0) ? (len == 0 ? (uint64_t)0 : ~(uint64_t)0)
                             : (len >= 64 ? ~(uint64_t)0 : (((uint64_t)1 << len) - 1));
  return (sp_int)((uint64_t)shifted & mask);
}
/* sp_int_to_s / sp_float_to_s moved to sp_alloc.h (shared so lib/sp_json.c can
   format numbers). String-interpolation of a nullable int slot: nil renders
   as the empty string (CRuby interpolates nil as ""), every other value as its
   decimal. */
const char*sp_int_interp(sp_oint n){return n.nil?sp_str_empty:sp_int_to_s(n.v);}
const char *sp_int_to_s_base(sp_int n, sp_int base) {
  if (base < 2 || base > 36) sp_raise_cls("ArgumentError", sp_sprintf("invalid radix %lld", (long long)base));
  if (base == 10) return sp_int_to_s(n);
  static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
  char tmp[72];
  int i = 0, neg = 0;
  uint64_t u;
  if (n < 0) { neg = 1; u = (uint64_t)0 - (uint64_t)n; }
  else { u = (uint64_t)n; }
  if (u == 0) {
    tmp[i++] = '0';
  } else if ((base & (base - 1)) == 0) {
    unsigned shift = (base == 16) ? 4u : (base == 2) ? 1u : (base == 8) ? 3u : (base == 4) ? 2u : 5u;
    uint64_t mask = (uint64_t)(base - 1);
    while (u > 0) { tmp[i++] = digits[u & mask]; u >>= shift; }
  } else {
    uint64_t ub = (uint64_t)base;
    while (u > 0) { tmp[i++] = digits[u % ub]; u /= ub; }
  }
  size_t len = (size_t)(neg + i);
  char *b = sp_str_alloc(len);
  size_t j = 0;
  if (neg) b[j++] = '-';
  while (i > 0) b[j++] = tmp[--i];
  b[j] = 0;
  sp_str_mark_ascii7(b);
  return b;
}
/* Inspect / to_s for an int? value. CRuby distinguishes the two on
   nil: `nil.to_s` is "" while `nil.inspect` is "nil". For a real
   integer they agree (Integer#to_s and #inspect are both the decimal
   form). Two wrappers keep call-site emit local. */
const char *sp_int_opt_inspect(sp_oint v) { return v.nil ? "nil" : sp_int_to_s(v.v); }
const char *sp_int_opt_to_s(sp_oint v)    { return v.nil ? "" : sp_int_to_s(v.v); }
sp_int sp_int_pow(sp_int base, sp_int exp) {
  if (exp < 0) sp_raise_cls("RangeError", "negative exponent");
  /* Exact square-and-multiply (the old pow(double) round-trip lost precision
     above 2^53 and saturated on overflow). Overflow follows the +/-/* mode:
     raise by default, wrap under SP_INT_OVERFLOW_MODE_WRAP. */
  sp_int r = 1, b = base;
  while (exp > 0) {
#ifdef SP_INT_OVERFLOW_MODE_WRAP
    if (exp & 1) r = (sp_int)((uintptr_t)r * (uintptr_t)b);
    exp >>= 1;
    if (exp) b = (sp_int)((uintptr_t)b * (uintptr_t)b);
#else
    if (exp & 1) { if (sp_int_mul_overflow_p(r, b, &r)) sp_raise_cls("RangeError", "integer overflow in **"); }
    exp >>= 1;
    if (exp) { if (sp_int_mul_overflow_p(b, b, &b)) sp_raise_cls("RangeError", "integer overflow in **"); }
#endif
  }
  return r;
}

/* ---- ARGV cache + ARGF cold ops -- relocated from spinel_rt.h. sp_argv /
   sp_argf_obj are extern (sp_argf.h), defined by the generated main(). ---- */
#include "sp_argf.h"

sp_StrArray *sp_argv_array_cache = NULL;
void *sp_argv_poly_cache = NULL;
int (*sp_argv_poly_shift)(sp_strelem *out) = NULL;

void *sp_main_obj = NULL;

sp_StrArray *sp_get_ARGV(void) {
  if (!sp_argv_array_cache) {
    sp_argv_array_cache = sp_StrArray_new();
    for (sp_int i = 0; i < sp_argv.len; i++) {
      /* frozen, as CRuby's are, and collectible like ENV's copies (sp_env_str) */
      unsigned char *m = (unsigned char *)sp_argv.data[i] - 1;
      if (*m == SP_STR_MARKER_HEAP) *m = SP_STR_MARKER_HEAP_FROZEN;
      sp_StrArray_push_e(sp_argv_array_cache, sp_String_new_shared(sp_argv.data[i]));
    }
  }
  return sp_argv_array_cache;
}
sp_StrArray *sp_loaded_features_cache = NULL;
/* Is `bare` one of the newline-separated features in `list`? */
static int sp_require_has(const char *list, const char *bare) {
  size_t bl = strlen(bare);
  for (const char *p = list; p && *p; ) {
    const char *e = strchr(p, '\n');
    size_t l = e ? (size_t)(e - p) : strlen(p);
    if (l == bl && memcmp(p, bare, l) == 0) return 1;
    p = e ? e + 1 : p + l;
  }
  return 0;
}
static const char *const *sp_load_seed_dirs;
static int sp_load_seed_n;
static const char *sp_load_seed_root;
void sp_load_path_seed(const char *const *dirs, int n, const char *feature_root) {
  sp_load_seed_dirs = dirs;
  sp_load_seed_n = n;
  sp_load_seed_root = feature_root;
}
/* The candidate whose path names file `<base>.rb`, or NULL. The candidates'
   paths are real, and `base` may run through a symlink, as written: a file
   that is there is named by its real path, as CRuby tells one file loaded
   under two names. A candidate's path is its file's without the `.rb`, and
   the whole of it for a file that has another name (a symlink `x.rb` to
   `x.txt`), so the real path is put the same way. */
static const sp_LoadCand *sp_require_cand(const char *base, const sp_LoadCand *cands, int n) {
  char file[4096], real[4096];
  snprintf(file, sizeof file, "%s.rb", base);
  size_t rl = realpath(file, real) ? strlen(real) : 0;
  if (rl > 3 && strcmp(real + rl - 3, ".rb") == 0) real[rl - 3] = 0;
  if (rl) base = real;
  for (int i = 0; i < n; i++)
    if (cands[i].path && strcmp(cands[i].path, base) == 0) return &cands[i];
  return NULL;
}
/* The loaded flags of files whose load began and raised (sp_load_file
   clears the flag): a require by a computed name may run such a file again,
   as CRuby retries a feature that failed (sp_require_search). Threads load
   files in parallel in the threaded runtime, so the list is behind a lock.
   It is kept here, not beside sp_load_file: sp_poly_cold.c may hold no
   writable static (poly-cold-test). */
#ifdef SP_THREADS
#include <pthread.h>
static pthread_mutex_t sp_failed_loads_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_FAILED_LOADS_LOCK()   sp_mutex_rt_lock(&sp_failed_loads_lock)
#define SP_FAILED_LOADS_UNLOCK() sp_mutex_rt_unlock(&sp_failed_loads_lock)
#else
#define SP_FAILED_LOADS_LOCK()   ((void)0)
#define SP_FAILED_LOADS_UNLOCK() ((void)0)
#endif
static int **sp_failed_loads;
static int sp_nfailed_loads;
void sp_load_note_failed(int *loaded) {
  SP_FAILED_LOADS_LOCK();
  int i = 0;
  while (i < sp_nfailed_loads && sp_failed_loads[i] != loaded) i++;
  if (i == sp_nfailed_loads) {
    int **n = realloc(sp_failed_loads, (size_t)(sp_nfailed_loads + 1) * sizeof *n);
    if (!n) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    sp_failed_loads = n;
    sp_failed_loads[sp_nfailed_loads++] = loaded;
  }
  SP_FAILED_LOADS_UNLOCK();
}
int sp_load_failed(const int *loaded) {
  int found = 0;
  SP_FAILED_LOADS_LOCK();
  for (int i = 0; i < sp_nfailed_loads && !found; i++) found = sp_failed_loads[i] == loaded;
  SP_FAILED_LOADS_UNLOCK();
  return found;
}
/* Is there a file `<base>.rb`, one the program was not compiled with? */
static int sp_require_on_disk(const char *base) {
  char file[4096]; struct stat st;
  return snprintf(file, sizeof file, "%s.rb", base) < (int)sizeof file && stat(file, &st) == 0 && S_ISREG(st.st_mode);
}
int sp_require_search(const char *path, const sp_LoadCand *cands, int n, const char *dir, int rel, int unplaced,
                      int (*require)(const char *, int *, void (*)(void))) {
  SP_GC_ROOT_STR(path);   /* (a temporary no frame roots, and the expansion allocates) */
  char p[4096];   /* no String header: sp_file_expand_path would look for one before it */
  snprintf(p, sizeof p, "%s", path ? path : "");
  size_t pl = strlen(p);
  int ruby_only = pl > 3 && strcmp(p + pl - 3, ".rb") == 0;
  if (ruby_only) p[pl -= 3] = 0;
  const sp_LoadCand *c = NULL;
  /* (a name no Ruby file has, compiled or not, is a C extension's, whose loader is `<name>.so.rb`) */
  int exts = ruby_only || pl + sizeof ".so" > sizeof p ? 1 : 2;
  for (int ext = 0; !c && ext < exts; ext++) {
    if (ext) snprintf(p + pl, sizeof p - pl, ".so");
    if (p[0] == '/' || rel || (p[0] == '.' && (p[1] == '/' || (p[1] == '.' && p[2] == '/')))) {
      const char *base = sp_file_expand_path_tilde(p, p[0] == '/' ? NULL : rel ? dir : NULL, 1);
      c = sp_require_cand(base, cands, n);
      if (!c && sp_require_on_disk(base)) exts = 1;
    }
    else {
      /* the entries of $LOAD_PATH as the program has left them, in order: each
         names a file of the program by its absolute path, and the compiler's
         feature root also the features the compiler maps to a file */
      sp_StrArray *lp = sp_get_load_path();
      for (sp_int k = 0; !c && k < sp_StrArray_length(lp); k++) {
        const char *entry = sp_StrArray_get(lp, k);
        if (!entry) continue;
        const char *base = sp_file_expand_path_tilde(p, entry, 1);
        c = sp_require_cand(base, cands, n);
        if (!c && sp_require_on_disk(base)) exts = 1;
        if (!c && sp_load_seed_root && strcmp(entry, sp_load_seed_root) == 0)
          for (int i = 0; i < n && !c; i++)
            if (cands[i].bare && sp_require_has(cands[i].bare, p)) c = &cands[i];
      }
    }
  }
  if (!c) sp_raise_load_error(path);
  if (c->top && unplaced && c->defines && c->loaded && !*c->loaded && !sp_load_failed(c->loaded)) {
    const char *base = strrchr(c->path, '/');
    sp_raise_cls("NotImplementedError", sp_sprintf("spinel: a file whose methods and classes are compiled at its literal require (%s.rb) is loaded ahead of it through a require by a computed name", base ? base + 1 : c->path));
  }
  if (c->top) return require(NULL, c->loaded, c->top);
  if (c->loaded) return *c->loaded ? 0 : (*c->loaded = 1);
  return 0;
}
SP_NORETURN void sp_raise_load_error(const char *feature) {
  /* (a computed require's path is often a temporary no frame roots, and a
     copy longer than sp_sprintf's stack buffer allocates before it reads
     the path again) */
  SP_GC_ROOT_STR(feature);
  const char *f = sp_sprintf("%s", feature ? feature : "");
  SP_GC_ROOT_STR(f);
  sp_exc_stage_key(sp_box_str_new(f));
  sp_raise_cls("LoadError", sp_sprintf("cannot load such file -- %s", f));
}
sp_StrArray *sp_get_loaded_features(void) {
  if (!sp_loaded_features_cache) sp_loaded_features_cache = sp_StrArray_new();
  return sp_loaded_features_cache;
}
sp_StrArray *sp_load_path_cache = NULL;
void (*sp_load_path_hook)(void) = NULL;
int sp_load_path_read = 0;
sp_StrArray *sp_get_load_path(void) {
  if (!sp_load_path_cache) {
    sp_load_path_cache = sp_StrArray_new();   /* (marked from here: the seeds allocate) */
    for (int i = 0; i < sp_load_seed_n; i++)
      sp_StrArray_push_e(sp_load_path_cache, sp_String_new_shared(sp_sprintf("%s", sp_load_seed_dirs[i])));
  }
  if (sp_load_path_hook) sp_load_path_hook();
  sp_load_path_read = 1;
  return sp_load_path_cache;
}
/* Ensure a current readable stream, or return 0 at total end of input.
   The files are the program's ARGV as it stands when ARGF needs the next
   one, taken off its front as each is opened, as CRuby's ARGF does; a file
   that does not open raises. With ARGV empty before any file, stdin. */
const char *sp_argf_inplace = NULL;
/* the in-place file ARGF writes to: stdout, from here until the next file
   (and past the last one, as CRuby's $stdout stays the last file) */
static void sp_argf_inplace_open(const char *fn, FILE *in) {
  struct stat st;
  if (fstat(fileno(in), &st) != 0) sp_file_raise_errno("rb_sysopen", fn);
  if (*sp_argf_inplace) {
    size_t n = strlen(fn), m = strlen(sp_argf_inplace);
    char *bak = malloc(n + m + 1);
    memcpy(bak, fn, n); memcpy(bak + n, sp_argf_inplace, m + 1);
    int r = rename(fn, bak);
    free(bak);
    if (r != 0) sp_file_raise_errno("rename", fn);
  }
  else if (unlink(fn) != 0) sp_file_raise_errno("unlink", fn);   /* (the open handle still reads it) */
  int fd = open(fn, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 07777);
  if (fd < 0) sp_file_raise_errno("rb_sysopen", fn);
  fflush(stdout);
  dup2(fd, 1);
  close(fd);
}
int sp_argf_ensure(void) {
  if (sp_argf_obj.cur) return 1;
  sp_strelem fne = NULL;
  int more;
  if (sp_argv_poly_shift) more = sp_argv_poly_shift(&fne);
  else {
    sp_StrArray *av = sp_get_ARGV();
    more = av->len > 0;
    if (more) fne = sp_StrArray_shift_e(av);
  }
  if (!more) {
    if (sp_argf_obj.started) return 0;
    sp_argf_obj.started = 1; sp_argf_obj.cur = stdin; sp_argf_obj.fname = &("\xff" "-")[1];
    return 1;
  }
  SP_GC_ROOT(fne);   /* off the Array now: its bytes live as long as the handle */
  const char *fn = SP_SEB(fne);
  sp_argf_obj.started = 1;
  if (!fn) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  sp_argf_obj.fname = sp_str_retained(fn);   /* marked with the ARGV globals */
  if (fn[0] == '-' && fn[1] == 0) { sp_argf_obj.cur = stdin; return 1; }
  FILE *f = sp_fopen_waits(fn, "r");
  if (!f) sp_file_raise_errno("rb_sysopen", fn);
  if (sp_argf_inplace) sp_argf_inplace_open(fn, f);
  sp_argf_obj.cur = f;
  return 1;
}
/* With nothing in stdio's buffer, ARGF waits for its file as IO#gets does
   (sp_io_wait_fd_readable): a trap proc runs during the wait, and the
   default SIGINT / SIGTERM raises in it. A line that comes in parts may
   still wait once more inside getline(3). */
static void sp_argf_wait(FILE *in) {
  sp_File tf; memset(&tf, 0, sizeof tf); tf.fp = in;
  if (sp_io_pending(&tf) == 0) sp_io_wait_fd_readable(fileno(in));
}
static int sp_argf_getc(FILE *in) {
  sp_argf_wait(in);
  return SP_SIG_BLOCKING(getc(in));
}
/* ARGF's line under another separator than "\n": a String, "" (paragraph
   mode: a run of blank lines ends a line and is skipped before the next) or
   NULL (nil: the rest of the file). A line does not run on into the next
   file, as CRuby's does not. */
/* the lines ARGF has read, across its files: `$.` after Kernel#gets, as
   CRuby's ARGF.lineno */
static sp_int sp_argf_lines;
/* `$. = n`: the number $. answers, and the one ARGF's next line follows */
sp_int sp_set_last_lineno(sp_int n) { sp_argf_lines = n; sp_last_lineno = n; return n; }
static const char *sp_argf_gets_sep(const char *sep) {
  int para = sep && sp_str_byte_len(sep) == 0;
  const char *term = para ? "\n\n" : sep;
  size_t tl = para ? 2 : sep ? sp_str_byte_len(sep) : 0;
  for (;;) {
    if (!sp_argf_ensure()) return NULL;
    FILE *in = sp_argf_obj.cur;
    int ch;
    if (para) {
      while ((ch = sp_argf_getc(in)) == '\n') { }
      if (ch != EOF) ungetc(ch, in);
    }
    size_t cap = 256, len = 0;
    char *buf = malloc(cap);
    int ended = 0;
    while ((ch = sp_argf_getc(in)) != EOF) {
      if (len + 1 >= cap) { cap *= 2; buf = realloc(buf, cap); }
      buf[len++] = (char)ch;
      if (tl && len >= tl && (unsigned char)ch == (unsigned char)term[tl - 1] &&
          memcmp(buf + len - tl, term, tl) == 0) { ended = 1; break; }
    }
    if (para && ended) {
      while ((ch = sp_argf_getc(in)) == '\n') { }
      if (ch != EOF) ungetc(ch, in);
    }
    if (len) {
      char *r = sp_str_alloc_raw(len + 1);
      memcpy(r, buf, len); r[len] = '\0';
      free(buf);
      sp_str_set_len(r, len);
      if (sp_enc_default_ext_bin) sp_str_mark_binary(r);
      sp_last_lineno = ++sp_argf_lines;
      return r;
    }
    free(buf);
    if (sp_argf_obj.cur && sp_argf_obj.cur != stdin) fclose(sp_argf_obj.cur);
    sp_argf_obj.cur = NULL;  /* EOF on this stream; advance on next ensure */
  }
}
const char *sp_argf_gets(void) {
  if (sp_rs_set) return sp_argf_gets_sep(sp_rs);   /* an assigned `$/` */
  /* getline answers the line whole, however long, with its byte count: a
     NUL inside the line neither ends it nor drops what follows (#4927) */
  static char *line = NULL;
  static size_t cap = 0;
  for (;;) {
    if (!sp_argf_ensure()) return NULL;
    sp_argf_wait(sp_argf_obj.cur);
    ssize_t n = SP_SIG_BLOCKING(getline(&line, &cap, sp_argf_obj.cur));
    if (n >= 0) {
      char *r = sp_str_alloc_raw((size_t)n + 1);
      memcpy(r, line, (size_t)n); r[n] = '\0';
      sp_str_set_len(r, (size_t)n);
      if (sp_enc_default_ext_bin) sp_str_mark_binary(r);
      sp_last_lineno = ++sp_argf_lines;
      return r;
    }
    if (sp_argf_obj.cur && sp_argf_obj.cur != stdin) fclose(sp_argf_obj.cur);
    sp_argf_obj.cur = NULL;  /* EOF on this stream; advance on next ensure */
  }
}
const char *sp_argf_read(void) {
  sp_String *s = sp_String_new(""); SP_GC_ROOT(s);
  const char *line;
  /* (read line by line, but a whole-stream read leaves $. and ARGF's count as they were, as CRuby's) */
  sp_int lines = sp_argf_lines, last = sp_last_lineno;
  while ((line = sp_argf_gets())) sp_String_append_n(s, line, sp_str_byte_len(line));
  sp_argf_lines = lines; sp_last_lineno = last;
  const char *r = sp_str_dup(s->data);
  if (sp_enc_default_ext_bin) sp_str_mark_binary((char *)r);
  return r;
}
sp_StrArray *sp_argf_readlines(void) {
  sp_StrArray *a = sp_StrArray_new(); SP_GC_ROOT(a);
  const char *line;
  while ((line = sp_argf_gets())) sp_StrArray_push_e(a, sp_String_new_shared(line));
  return a;
}
/* ARGF's line under a separator, a limit or chomp:, as IO#gets reads them
   (sp_File_gets_limit), from the file ARGF is on; at the end of one it goes
   on to the next. */
const char *sp_argf_gets_limit(const char *sep, sp_oint limit, sp_bool chomp) {SP_GC_ROOT_STR(sep);
  for (;;) {
    if (!sp_argf_ensure()) return NULL;
    const char *r = sp_File_gets_limit(sp_io_argf(sp_argf_obj.cur), sep, limit, chomp);
    if (r) { sp_last_lineno = ++sp_argf_lines; return r; }
    if (sp_argf_obj.cur != stdin) fclose(sp_argf_obj.cur);
    sp_argf_obj.cur = NULL;
    sp_io_argf(NULL);
  }
}
sp_StrArray *sp_argf_readlines_sep(const char *sep, sp_int limit, sp_bool chomp) {SP_GC_ROOT_STR(sep);
  sp_StrArray *a = sp_StrArray_new(); SP_GC_ROOT(a);
  const char *line;
  while ((line = sp_argf_gets_limit(sep, limit ? sp_oint_of(limit) : sp_oint_nil(), chomp)))
    sp_StrArray_push_e(a, sp_String_new_shared(line));
  return a;
}
/* CRuby opens the next file to name it, so ARGV loses it here too */
const char *sp_argf_filename(void) {
  sp_argf_ensure();
  return sp_argf_obj.fname ? sp_argf_obj.fname : &("\xff" "-")[1];
}
sp_bool sp_argf_eof(void) { return !sp_argf_ensure(); }

/* ---- Float/String Range value-type ops -- relocated from spinel_rt.h.
   0 optcarrot uses; reach only sp_range.h + lib-visible sp_float_to_s/
   sp_str_inspect/sp_str_eq/sp_StrArray_from_string_range/sp_sprintf. ---- */

/* A NaN bound compares with nothing, so CRuby refuses a range that has one
   and another bound to compare it with; a beginless or endless one is kept. */
static void sp_frange_check(sp_float f, sp_float l, sp_int om) {
  if (!(om & SP_FRANGE_NO_BEGIN) && !(om & SP_FRANGE_NO_END) && (f != f || l != l))
    sp_raise_cls("ArgumentError", "bad value for range");
}
sp_FloatRange sp_frange_new_o(sp_float f, sp_float l, sp_int e, sp_int om) {
  sp_frange_check(f, l, om);
  return (sp_FloatRange){ .first = f, .last = l, .excl = e, .omitted = om };
}
static sp_bool sp_frange_contains(sp_FloatRange r, sp_range_end_t x) {
  if (x.flt && isnan(x.f)) return 0;
  if (r.first != -HUGE_VAL && sp_range_end_order(x, sp_frange_lo(r)) < 0) return 0;
  if (r.last == HUGE_VAL) return 1;
  int c = sp_range_end_order(x, sp_frange_hi(r));
  return r.excl ? c < 0 : c <= 0;
}
sp_bool sp_frange_cover(sp_FloatRange r, sp_float x) {
  return sp_frange_contains(r, (sp_range_end_t){ .flt = 1, .f = x });
}
sp_bool sp_frange_cover_i(sp_FloatRange r, sp_int x) {
  return sp_frange_contains(r, (sp_range_end_t){ .i = x });
}
sp_bool sp_frange_eq(sp_FloatRange a, sp_FloatRange b) {
  return a.excl == b.excl && !((a.omitted ^ b.omitted) & (SP_FRANGE_NO_BEGIN | SP_FRANGE_NO_END)) &&
         sp_range_end_order(sp_frange_lo(a), sp_frange_lo(b)) == 0 &&
         sp_range_end_order(sp_frange_hi(a), sp_frange_hi(b)) == 0;
}
const char *sp_frange_inspect(sp_FloatRange r) {
  /* an OMITTED bound prints as nothing; an explicit infinity prints itself */
  const char *lo = (r.omitted & SP_FRANGE_NO_BEGIN) ? ""
                 : (r.omitted & SP_FRANGE_INT_BEGIN) ? sp_sprintf("%lld", (long long)r.int_first)
                 : sp_float_to_s(r.first);
  /* the begin's text is a new String the end's can collect */
  SP_GC_ROOT_STR(lo);
  const char *hi = (r.omitted & SP_FRANGE_NO_END) ? ""
                 : (r.omitted & SP_FRANGE_INT_END) ? sp_sprintf("%lld", (long long)r.int_last)
                 : sp_float_to_s(r.last);
  SP_GC_ROOT_STR(hi);
  return sp_sprintf("%s%s%s", lo, r.excl ? "..." : "..", hi);
}
sp_RbVal sp_box_frange(sp_FloatRange v) {
  sp_FloatRange *p = (sp_FloatRange *)sp_gc_alloc(sizeof(sp_FloatRange), NULL, NULL);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_FLOAT_RANGE);
}
/* Float#max: the exclusive form has no greatest element (Ruby raises). */
sp_float sp_frange_max(sp_FloatRange r) {
  if (r.excl) sp_raise_cls("TypeError", "cannot exclude end value with non Integer begin value");
  return r.last;
}
/* The members of a String Range by its two ends, NULL for a nil one */
sp_StrArray *sp_srange_members(const char *first, const char *last, sp_int excl) {
  if (!first) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (!last) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  return sp_StrArray_from_string_range(first, last, excl);
}
sp_StrArray *sp_srange_to_a(sp_StrRange r) {
  SP_GC_ROOT_SRANGE(r);
  return sp_srange_members(r.first ? sp_srange_first(r) : NULL, r.last ? sp_srange_last(r) : NULL, r.excl);
}
/* Range#first(n) and Range#take(n) on a String Range: the first n members,
   walked by succ and stopped at n, so an endless range (last NULL) answers
   without being converted to an array. first of a beginless range is the
   RangeError CRuby names; take, which iterates, the TypeError of the walk. */
typedef struct { sp_StrArray *a; sp_int n; } sp_srange_take_st;
static int sp_srange_take_push(const char *m, void *arg) {
  sp_srange_take_st *st = (sp_srange_take_st *)arg;
  sp_StrArray_push_e(st->a, sp_String_new_shared(m));
  return st->a->len >= st->n;
}
sp_StrArray *sp_srange_first_n(sp_RbVal box, sp_int n, int take) {
  SP_GC_ROOT_RBVAL(box);
  sp_StrRange r = *(sp_StrRange *)box.v.p;
  const char *cur = sp_srange_first(r), *last = sp_srange_last(r);
  SP_GC_ROOT_STR(cur); SP_GC_ROOT_STR(last);
  if (n < 0) sp_raise_cls("ArgumentError", take ? "attempt to take negative size" : "negative array size (or size too big)");
  /* first(n) makes its Array of n before it walks (range_first), and so
     does Enumerable#take (enum_take) */
  if (n > SP_ARY_MAX_SIZE) sp_ary_size_too_big();
  if (!cur) {
    if (take) sp_raise_cls("TypeError", "can't iterate from NilClass");
    sp_raise_cls("RangeError", "cannot get the first element of beginless range");
  }
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  if (n == 0) return a;
  if (last) {
    sp_srange_take_st st = { a, n };
    sp_str_upto_each(cur, last, r.excl, sp_srange_take_push, &st);
    return a;
  }
  for (; a->len < n; cur = sp_str_succ(cur)) {
    size_t len = sp_str_byte_len(cur);
    sp_StrArray_push_e(a, sp_String_new_shared(sp_str_from_bytes(cur, len)));
    if (len == 0) break;   /* (the empty String has no successor) */
  }
  return a;
}
sp_bool sp_srange_eq(sp_StrRange a, sp_StrRange b) {
  return a.excl == b.excl && a.sym == b.sym && sp_str_eq(sp_srange_first(a), sp_srange_first(b)) &&
         sp_str_eq(sp_srange_last(a), sp_srange_last(b));
}
/* #include? / #member?: whether the walk String#upto takes meets x, as
   CRuby's rb_str_include_range_p, stopping at the first equal member;
   CRuby refuses to answer for a beginless or endless range. */
static int sp_srange_include_i(const char *m, void *arg) {
  const char **v = (const char **)arg;
  if (!sp_str_eq(m, *v)) return 0;
  *v = NULL;
  return 1;
}
sp_bool sp_srange_include(sp_StrRange r, const char *x) {
  SP_GC_ROOT_SRANGE(r);
  if (!r.first || !r.last)
    sp_raise_cls("TypeError", "cannot determine inclusion in beginless/endless ranges");
  if (!x) return 0;
  const char *first = sp_srange_first(r), *last = sp_srange_last(r);
  size_t sl = sp_str_byte_len(first), el = sp_str_byte_len(last), xl = sp_str_byte_len(x);
  /* For single ASCII bytes membership checks both bounds directly.
     A Symbol range still follows succession. */
  if (!r.sym && sl == 1 && el == 1 && xl == 1 && (unsigned char)*first < 128 &&
      (unsigned char)*last < 128 && (unsigned char)*x < 128)
    return sp_srange_cover(r, x);
  /* Two all-digit ends of at most 18 digits: sp_str_upto_each walks the
     numbers between, each zero-padded to the begin's width, so x is one of
     them when it is all digits, its number lies between the ends, and its
     length is that width or its number's own, the longer. Answered from x
     alone, where the walk built every string up to it
     (('1'..'200000').include?('199999') built 199,999 of them). */
  int digits = sl > 0 && el > 0 && sl <= 18 && el <= 18;
  for (size_t i = 0; digits && i < sl; i++) if (first[i] < '0' || first[i] > '9') digits = 0;
  for (size_t i = 0; digits && i < el; i++) if (last[i] < '0' || last[i] > '9') digits = 0;
  if (digits) {
    if (xl == 0 || xl > 19) return 0;
    unsigned long long n = 0;
    size_t lead = 0;
    for (size_t i = 0; i < xl; i++) {
      if (x[i] < '0' || x[i] > '9') return 0;
      n = n * 10 + (unsigned long long)(x[i] - '0');
      if (n == 0) lead = i + 1;
    }
    size_t own = xl - lead;   /* (the digits of n, 1 for 0) */
    if (own == 0) own = 1;
    if (xl != (own > sl ? own : sl)) return 0;
    unsigned long long bi = strtoull(first, NULL, 10), ei = strtoull(last, NULL, 10);
    return n >= bi && (r.excl ? n < ei : n <= ei);
  }
  const char *v = x;
  SP_GC_ROOT_STR(v);
  sp_str_upto_each(first, last, r.excl, sp_srange_include_i, &v);
  return v == NULL;
}
/* #cover? / #=== compare lexicographically, no materialization. */
sp_bool sp_srange_cover(sp_StrRange r, const char *x) {
  if (!x) return 0;
  if (r.first && sp_str_cmp_bytes(x, sp_srange_first(r)) < 0) return 0;
  if (r.last) { int d = sp_str_cmp_bytes(x, sp_srange_last(r)); if (r.excl ? d >= 0 : d > 0) return 0; }
  return 1;
}
/* An excluded String end has no predecessor operation. Max walks the
   members to find the greatest one. */
static const char *sp_srange_walk_max(sp_StrRange r) {
  sp_StrArray *a = sp_srange_to_a(r); SP_GC_ROOT(a);
  const char *best = NULL; SP_GC_ROOT_STR(best);
  for (sp_int i = 0; i < sp_StrArray_length(a); i++) {
    const char *s = sp_StrArray_get(a, i);
    if (!best || sp_str_cmp_bytes(s, best) > 0) best = s;
  }
  return best;
}
const char *sp_srange_min_v(sp_StrRange r) {
  if (!r.first) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
  if (r.last) {
    int order = sp_str_cmp_bytes(sp_srange_first(r), sp_srange_last(r));
    if (order > 0 || (order == 0 && r.excl)) return NULL;
  }
  return sp_srange_first(r);
}
const char *sp_srange_max_v(sp_StrRange r) {
  if (!r.last) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
  if (r.excl) {
    if (!r.first) sp_raise_cls("RangeError", "cannot get the maximum of beginless range with custom comparison method");
    return sp_srange_walk_max(r);
  }
  if (r.first && sp_str_cmp_bytes(sp_srange_first(r), sp_srange_last(r)) > 0) return NULL;
  return sp_srange_last(r);
}
const char *sp_srange_to_s(sp_StrRange r) {
  SP_GC_ROOT_SRANGE(r);
  return sp_sprintf("%s%s%s", r.first ? sp_srange_first(r) : sp_str_empty,
                    r.excl ? "..." : "..", r.last ? sp_srange_last(r) : sp_str_empty);
}
/* The begin's inspect is a new String the end's inspect can collect, and
   the caller's range is a by-value pair nothing may root (#8322): both
   ends and the first answer are held here. */
const char *sp_srange_inspect(sp_StrRange r) {
  SP_GC_ROOT_SRANGE(r);
  const char *f = sp_srange_first(r), *l = sp_srange_last(r);
  /* a Range of Symbols shows its ends as Symbols (:a..:c) */
  const char *(*show)(const char *) = r.sym ? sp_sym_inspect_name : sp_str_inspect;
  const char *lo = f ? show(f) : sp_str_empty;
  SP_GC_ROOT_STR(lo);
  const char *hi = l ? show(l) : sp_str_empty;
  SP_GC_ROOT_STR(hi);
  return sp_sprintf("%s%s%s", lo, r.excl ? "..." : "..", hi);
}
/* A boxed String range holds its two endpoint strings: the box marks them,
   and they are rooted while it is allocated. With no scanner the endpoints
   were swept under a live range, and a `("a1".."z1")` read back as
   `"".."t1"` once a collection had reused them (kw_splat_struct_data_arg_order
   on the 32-bit target). */
static void sp_srange_scan(void *p) {
  sp_StrRange *r = (sp_StrRange *)p;
  sp_gc_mark(r->first);
  sp_gc_mark(r->last);
}
sp_RbVal sp_box_srange(sp_StrRange v) {
  SP_GC_ROOT_SRANGE(v);
  sp_StrRange *p = (sp_StrRange *)sp_gc_alloc(sizeof(sp_StrRange), NULL, sp_srange_scan);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_STR_RANGE);
}

/* An endless String Range (last NULL) walked as it is read: String#succ from
   the begin, stepping `step` successors at a time, one fresh handle per String,
   through the fiber-generator path (the String Range's mirror of
   sp_endless_range_gen), so #next, #first(n) and a lazy chain over it need no
   member Array, which an endless range cannot make. The capture holds the
   begin, which its scan marks. */
typedef struct { struct sp_String_s *first; sp_int step; int sym; } sp_endless_srange_cap;
static void sp_endless_srange_cap_scan(void *p) {
  sp_endless_srange_cap *cap = (sp_endless_srange_cap *)p;
  sp_gc_mark(cap->first);
}
/* the walk of a String (or Symbol) Range by an Integer past the Fixnums:
   CRuby adds it to the begin, which raises when the walk starts */
static void sp_srange_plus_int_gen(sp_Fiber *f) {
  (void)f;
  sp_raise_cls("TypeError", "no implicit conversion of Integer into String");
}
static void sp_ssym_range_plus_int_gen(sp_Fiber *f) {
  (void)f;
  sp_raise_cls("NoMethodError", "undefined method '+' for an instance of Symbol");
}
static void sp_endless_srange_gen(sp_Fiber *f) {
  sp_endless_srange_cap *cap = (sp_endless_srange_cap *)f->user_data;
  const char *cur = sp_str_dup(cap->first->data);
  SP_GC_ROOT_STR(cur);
  for (;;) {
    /* a Range of Symbols yields the Symbol of the name */
    size_t len = sp_str_byte_len(cur);
    if (cap->sym) sp_Fiber_yield(sp_box_sym(sp_sym_intern_n_fn(cur, len)));   /* the program's interner */
    else sp_Fiber_yield(sp_box_obj(sp_String_new_unfrozen(cur), SP_BUILTIN_STRBUF));
    if (len == 0) return;   /* (the empty String has no successor: it is the only member) */
    cur = sp_str_succ_n(cur, cap->step);
  }
}
/* The Enumerator over the boxed endless String Range `box`, stepping `step`
   members at a time; it reports `box` as its source. */
sp_Enumerator *sp_srange_endless_enum(sp_RbVal box, sp_int step) {
  SP_GC_ROOT_RBVAL(box);
  sp_StrRange range = *(sp_StrRange *)box.v.p;
  if (!range.first) sp_raise_cls("TypeError", "can't iterate from NilClass");
  sp_endless_srange_cap *cap = (sp_endless_srange_cap *)sp_gc_alloc(sizeof *cap, NULL, sp_endless_srange_cap_scan);
  SP_GC_ROOT(cap);
  cap->first = range.first;
  cap->step = step;
  cap->sym = range.sym;
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_endless_srange_gen, cap, sp_box_nil());
  e->source = box; e->has_src = TRUE;   /* it inspects as the Range's own */
  e->size_nil = TRUE;   /* and has no size, as a String Range's own is nil */
  return e;
}
/* Range#step(n) and Range#%(n) on a String Range without a block: an
   Enumerator over every n-th member. A bounded range's stepped members are
   materialized; an endless one's follow by succ (sp_srange_endless_enum).
   `label` is the name the Enumerator inspects with ("step" or "%"). The Range
   is boxed first and held, for the Enumerator to report as its source.
   `written` says the step was given: the label then carries it, `step(2)`;
   a bare step is labeled `step`, as CRuby shows it. */
sp_Enumerator *sp_srange_stepped_enum(sp_RbVal src, sp_int n, const char *label, int written) {
  SP_GC_ROOT_STR(label);
  SP_GC_ROOT_RBVAL(src);
  sp_StrRange r = *(sp_StrRange *)src.v.p;
  SP_GC_ROOT_SRANGE(r);
  /* a bare step of a beginless Range: CRuby's ArgumentError at the call
     (a bounded or endless one steps by 1) */
  if (!written && !r.first) sp_raise_cls("ArgumentError", "step is required for non-numeric ranges");
#if INTPTR_MAX > 0x7fffffff
  /* CRuby walks a String Range by succ only for a Fixnum step; any other
     Integer is added to the String (or Symbol), which has no such + */
  int past_fixnum = n > (sp_int)0x3fffffffffffffffLL || n < -(sp_int)0x4000000000000000LL;
#else
  int past_fixnum = 0;
#endif
  sp_Enumerator *e;
  if (past_fixnum) e = sp_Enumerator_new_gen(r.sym ? sp_ssym_range_plus_int_gen : sp_srange_plus_int_gen, NULL, sp_box_nil());
  else if (r.last) {
    /* (a beginless range raises its TypeError here) */
    sp_StrArray *all = sp_srange_to_a(r);
    SP_GC_ROOT(all);
    sp_StrArray *v = sp_StrArray_new();
    SP_GC_ROOT(v);
    /* a step of 0 or less yields the first member and counts on past every
       other one, as CRuby's walk does */
    sp_int by = n > 0 ? n : sp_StrArray_length(all) + 1;
    for (sp_int i = 0; i < sp_StrArray_length(all); i += by) sp_StrArray_push_e(v, sp_StrArray_get_e(all, i));
    sp_PolyArray *items;
    if (r.sym) {   /* the members of a Range of Symbols are Symbols (the program's interner) */
      items = sp_PolyArray_new();
      SP_GC_ROOT(items);
      for (sp_int i = 0; i < sp_StrArray_length(v); i++)
        sp_PolyArray_push(items, sp_box_sym(sp_json_sym_intern_fn(sp_StrArray_get(v, i))));
    }
    else items = sp_StrArray_to_poly_fmt(v);
    e = sp_Enumerator_new_from_items(items);
  }
  else {
    if (n <= 0) sp_raise_cls("ArgumentError", "step can't be 0");
    e = sp_srange_endless_enum(src, n);
  }
  SP_GC_ROOT(e);
  /* a step written without its argument keeps the label as written */
  return sp_enum_with_src(e, src, written ? sp_sprintf("%s(%lld)", label, (long long)n) : label);
}

/* ---- Float leaf ops (opt_inspect/opt_to_s/denominator/numerator/
   to_i_checked) -- relocated from spinel_rt.h. 0 optcarrot uses; reach
   only lib-visible sp_float_to_s (sp_alloc.h)/
   sp_float_to_rational (sp_format.h)/sp_raise_cls/sp_sprintf. ---- */

/* float? (nullable float) counterparts: a non-nil value formats exactly
   like a plain Float (delegates to sp_float_to_s), nil renders "nil"
   (inspect) / "" (to_s). */
const char *sp_float_opt_inspect(sp_ofloat v) { return v.nil ? "nil" : sp_float_to_s(v.v); }
const char *sp_float_opt_to_s(sp_ofloat v)    { return v.nil ? "" : sp_float_to_s(v.v); }
/* Float#numerator / #denominator. A non-finite Float has no rational form, so
   CRuby answers the value itself and 1 rather than converting (#3011).
   Each part is read on its own: a whole Float's denominator is 1 however
   large its numerator, and a fraction's numerator is its odd mantissa
   however small its denominator ((-1e-20).numerator fits; its Rational
   does not). */
sp_int sp_float_denominator(sp_float f) {
  if (isnan(f) || isinf(f) || f == floor(f)) return 1;
  return sp_float_to_rational(f).den;
}
sp_RbVal sp_float_numerator(sp_float f) {
  if (isnan(f) || isinf(f)) return sp_box_float(f);
  if (f != floor(f)) {
    int e;
    double m = frexp((double)f, &e);
    while (m != floor(m)) m *= 2.0;
    if (fabs(m) <= (double)INTPTR_MAX) return sp_box_int((sp_int)m);
  }
  return sp_box_int(sp_float_to_rational(f).num);
}
/* Float#to_i whose integer value escapes int64: CRuby promotes to Bignum;
   until the promotion plan covers statically-int results (#2024), raise
   loudly instead of saturating silently. NaN/Inf raise FloatDomainError. */
sp_int sp_float_to_i_checked_slow(sp_float f) {
  if (isnan(f) || isinf(f)) sp_raise_cls("FloatDomainError", isnan(f) ? "NaN" : f > 0 ? "Infinity" : "-Infinity");
  if (f >= -(sp_float)INTPTR_MIN || f < (sp_float)INTPTR_MIN)  /* exact at either sp_int width */
    sp_raise_cls("RangeError", "float out of Integer range (Bignum promotion pending)");
  return (sp_int)f;
}

void sp_float_arg_range_error(sp_float f) {
  if (!isfinite(f))
    sp_raise_cls("RangeError", sp_sprintf("float %s out of range of integer",
                 isnan(f) ? "NaN" : f > 0 ? "Inf" : "-Inf"));
  sp_raise_cls("RangeError", sp_sprintf("float %.10g out of range of integer", f));
}

/* ---- Box helpers (0 optcarrot uses) -- relocated from spinel_rt.h. ---- */

/* box a sp_Bigint* into a poly slot (heterogeneous container element, or a
   promote-mode overflow result). */
extern int sp_bigint_mag_u64(sp_Bigint *b, uint64_t *out);   /* 1 iff |b| < 2^64 */
/* Ruby has ONE Integer: a value small enough for the inline representation
   IS the inline one, whoever computed it. Every bigint operation used to box
   its result as a Bignum whatever its size, so `big & 0xffff_ffff`, and
   equally `big * 0` and `big - (big - 7)`, answered a Bignum holding 0, 7 or
   a 32-bit mask -- right when printed or compared, and refused by every
   consumer that decides on the tag: IO::Buffer's u32 lane called such a
   value "bignum too big to convert into 'unsigned int'" (#4594). Normalize
   on the way into the poly slot, the same range test sp_box_i64 makes, so
   the tag says what the value is. INTPTR_MIN stays a Bignum: the inline
   representation spells it nil. */
sp_RbVal sp_box_bigint(sp_Bigint *b) {
  uint64_t mag;
  if (b && sp_bigint_mag_u64(b, &mag) && mag <= (uint64_t)INTPTR_MAX) {
    sp_int v = (sp_int)mag;
    return sp_box_int(sp_bigint_sign(b) < 0 ? -v : v);
  }
  sp_RbVal r; r.tag = SP_TAG_BIGINT; r.cls_id = 0; r.v.p = b; return r;
}
int64_t sp_unbox_i64(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return (int64_t)v.v.i;
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_to_int((sp_Bigint *)v.v.p);
  if (v.tag == SP_TAG_FLT) return (int64_t)v.v.f;
  return 0;
}
sp_RbVal sp_box_i64(int64_t v) {
  if (v >= (int64_t)INTPTR_MIN && v <= (int64_t)INTPTR_MAX) return sp_box_int((sp_int)v);
  return sp_box_bigint(sp_bigint_new_int(v));
}
sp_RbVal sp_box_u64(uint64_t v) {
  if (v > (uint64_t)INT64_MAX) return sp_box_bigint(sp_bigint_new_u64(v));
  return sp_box_i64((int64_t)v);
}

/* A Bignum into an ffi :int64 / :uint64 argument, as the ffi gem's NUM2LL
   and NUM2ULL take it: the whole value when the C type holds it, else
   RangeError, never its low 64 bits. An unsigned one also takes a negative
   value down to -2**63, as its two's complement. */
int64_t sp_ffi_i64_of_big(sp_Bigint *b) {
  uint64_t u;
  int neg = b && sp_bigint_sign(b) < 0;
  if (!sp_bigint_mag_u64(b, &u) || u > (uint64_t)INT64_MAX + (neg ? 1 : 0))
    sp_raise_cls("RangeError", "bignum too big to convert into 'long long'");
  return neg ? (int64_t)(0 - u) : (int64_t)u;
}
uint64_t sp_ffi_u64_of_big(sp_Bigint *b) {
  uint64_t u;
  if (!sp_bigint_mag_u64(b, &u))
    sp_raise_cls("RangeError", "bignum too big to convert into 'unsigned long long'");
  if (!b || sp_bigint_sign(b) >= 0) return u;
  if (u > (uint64_t)INT64_MAX + 1)
    sp_raise_cls("RangeError", "bignum out of range of unsigned long long");
  return 0 - u;
}
/* A boxed value into one: an Integer, a Bignum as above, a Float truncated
   when the C type holds it; anything else (and a Float past the range)
   as an ffi integer argument converts and raises */
sp_int sp_poly_arg_int_chk_slow(sp_RbVal v);
int64_t sp_ffi_int64_of_slow(sp_RbVal v, int is_unsigned) {
  if (v.tag == SP_TAG_BIGINT)
    return is_unsigned ? (int64_t)sp_ffi_u64_of_big((sp_Bigint *)v.v.p) : sp_ffi_i64_of_big((sp_Bigint *)v.v.p);
  if (v.tag == SP_TAG_FLT) {
    double d = v.v.f;
    if (d >= -9223372036854775808.0 && d < (is_unsigned ? 18446744073709551616.0 : 9223372036854775808.0))
      return d >= 9223372036854775808.0 ? (int64_t)(uint64_t)d : (int64_t)d;
  }
  return (int64_t)sp_poly_arg_int_chk_slow(v);
}
/* A boxed value as an extra argument of a variadic ffi_func: the 64 bits
   of an Integer from -2**63 to 2**64-1, for `%lld` or `%llu`. A varargs
   call has one C type per argument, so a value that is no Integer raises. */
int64_t sp_ffi_vararg_i64(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return (int64_t)v.v.i;
  if (v.tag != SP_TAG_BIGINT) sp_raise_cls("TypeError", "ffi variadic argument: a boxed value must be an Integer");
  sp_Bigint *b = (sp_Bigint *)v.v.p;
  return b && sp_bigint_sign(b) < 0 ? sp_ffi_i64_of_big(b) : (int64_t)sp_ffi_u64_of_big(b);
}
sp_RbVal sp_box_encoding(sp_Encoding e) { sp_RbVal r; r.tag = SP_TAG_ENCODING; r.cls_id = 0; r.v.s = sp_encoding_name(e); return r; }
/* Encoding.find(name) with a name known at run time: an Encoding answers
   itself, a name or alias the encoding it names (case-insensitively, as
   CRuby), "locale" UTF-8, "external" / "filesystem" the default external
   and "internal" the default internal; anything else is CRuby's
   ArgumentError. */
static const char *const sp_encoding_names[][2] = {
#include "sp_encoding_names.h"
  { NULL, NULL } };
/* Encoding.default_external and default_internal (NULL for nil), by name */
static const char *sp_enc_default_ext = "UTF-8", *sp_enc_default_int;
unsigned char sp_enc_default_ext_bin;
/* The encoding a name or alias names (case-insensitively, as CRuby), with
   "locale" UTF-8 and "external" / "filesystem" the default external; NULL
   for a name no encoding has */
static const char *sp_encoding_canon(const char *n) {
  if (!strcasecmp(n, "locale")) return "UTF-8";
  if (!strcasecmp(n, "external") || !strcasecmp(n, "filesystem")) return sp_enc_default_ext;
  for (int i = 0; sp_encoding_names[i][0]; i++)
    if (!strcasecmp(n, sp_encoding_names[i][0])) return sp_encoding_names[i][1];
  return NULL;
}
/* sp_encoding_canon for the other runtime units (String#undump's
   force_encoding suffix) */
const char *sp_encoding_canon_name(const char *n) { return n ? sp_encoding_canon(n) : NULL; }
/* The encoding in a mode such as "r:utf-8": 1 for ASCII-8BIT, 0 for another
   encoding (a read is UTF-8 here), -1 for a name no encoding has */
static int sp_io_mode_enc(const char *name) {
  const char *n = sp_encoding_canon(name);
  if (!n) return -1;
  return !strcmp(n, "ASCII-8BIT");
}
/* ...as the handle's ext_enc value: 2 ASCII-8BIT, 3 US-ASCII, 1 another; -1
   for a name no encoding has */
static int sp_io_mode_ext_enc(const char *s) {
  char name[64];
  snprintf(name, sizeof name, "%.*s", (int)strcspn(s, ":"), s);
  const char *n = sp_encoding_canon(name);
  if (!n) return -1;
  return !strcmp(n, "ASCII-8BIT") ? 2 : !strcmp(n, "US-ASCII") ? 3 : 1;
}
/* File.open(path, encoding: v) with v known at run time: an Encoding or a
   name ("ext:int" too); anything else leaves the handle as it is */
sp_File *sp_File_with_enc_val(sp_File *f, sp_RbVal v) {
  const char *s = v.tag == SP_TAG_ENCODING ? v.v.s : sp_rbval_string_bytes(v);
  if (s) {
    int e = sp_io_mode_ext_enc(s);
    if (e >= 0) f->ext_enc = (unsigned char)e;
  }
  return f;
}
sp_RbVal sp_encoding_find(sp_RbVal v) {
  if (v.tag == SP_TAG_ENCODING) return v;
  if (!sp_rbval_is_string(v)) {
    const char *cn = v.tag == SP_TAG_NIL ? "nil" : v.tag == SP_TAG_INT ? "Integer"
                   : v.tag == SP_TAG_FLT ? "Float" : v.tag == SP_TAG_SYM ? "Symbol"
                   : v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false") : "Object";
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", cn));
  }
  const char *n = sp_rbval_string_bytes(v);
  if (!strcasecmp(n, "internal")) return sp_encoding_default_internal();
  const char *cn = sp_encoding_canon(n);
  if (cn) return sp_box_encoding((sp_Encoding){ cn });
  sp_raise_cls("ArgumentError", sp_sprintf("unknown encoding name - %s", n));
  return sp_box_nil();
}
sp_RbVal sp_encoding_default_external(void) { return sp_box_encoding((sp_Encoding){ sp_enc_default_ext }); }
/* IO#external_encoding: the encoding #set_encoding chose (UTF-8 or
   ASCII-8BIT, sp_File.ext_enc), else for a handle that reads, ASCII-8BIT in
   binmode and Encoding.default_external otherwise, and nil for one that
   only writes, as CRuby answers it (`$stdout.external_encoding` is nil). */
sp_RbVal sp_File_external_encoding(void *fp) {
  sp_File *f = (sp_File *)fp;
  /* what the handle was given stays, open or closed: set_encoding's choice,
     binmode, a "b" mode, a socket's kind (a socket reads binary; its mode
     names its kind, not an access mode) */
  if (f->ext_enc == 2) return sp_box_encoding((sp_Encoding){ &("\xff" "ASCII-8BIT")[1] });
  if (f->ext_enc == 3) return sp_box_encoding((sp_Encoding){ &("\xff" "US-ASCII")[1] });
  if (f->ext_enc) return sp_box_encoding((sp_Encoding){ &("\xff" "UTF-8")[1] });
  if (f->is_sock || f->bin_flag) return sp_box_encoding((sp_Encoding){ &("\xff" "ASCII-8BIT")[1] });
  const char *m = f->mode && f->mode[0] ? f->mode : "r";
  if (strchr(m, 'b')) return sp_box_encoding((sp_Encoding){ &("\xff" "ASCII-8BIT")[1] });
  /* a closed handle given nothing answers the default external, as CRuby's
     does, whichever way it was open (sp_File_binmode_p would raise IOError) */
  if (sp_File_closed_p(f)) return sp_encoding_default_external();
  /* a handle that can write (w, a, or +) is given no encoding: nil; one
     that only reads, the default external */
  if (m[0] != 'r' || strchr(m, '+')) return sp_box_nil();
  return sp_encoding_default_external();
}
sp_RbVal sp_encoding_default_internal(void) {
  return sp_enc_default_int ? sp_box_encoding((sp_Encoding){ sp_enc_default_int }) : sp_box_nil();
}
/* Encoding.default_external = v and default_internal = v: an Encoding or a
   name, and nil for the internal one. The value is the assignment's. A read
   follows the external one between UTF-8 and ASCII-8BIT
   (sp_File_reads_binary); another encoding is kept for the getters. */
sp_RbVal sp_encoding_set_default_external(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) sp_raise_cls("ArgumentError", "default external can not be nil");
  sp_RbVal e = sp_encoding_find(v);
  if (e.tag == SP_TAG_ENCODING && e.v.s) {
    sp_enc_default_ext = e.v.s;
    sp_enc_default_ext_bin = !strcmp(e.v.s, "ASCII-8BIT");
  }
  return v;
}
sp_RbVal sp_encoding_set_default_internal(sp_RbVal v) {
  sp_RbVal e = v.tag == SP_TAG_NIL ? v : sp_encoding_find(v);
  sp_enc_default_int = e.tag == SP_TAG_ENCODING ? e.v.s : NULL;
  return v;
}
/* Encoding.list: an Encoding for every name it may answer, in CRuby's order */
static const char *const sp_encoding_list_names[] = {
#include "sp_encoding_list.h"
  NULL };
sp_PolyArray *sp_encoding_list(void) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; sp_encoding_list_names[i]; i++)
    sp_PolyArray_push(a, sp_box_encoding((sp_Encoding){ sp_encoding_list_names[i] }));
  return a;
}
/* Encoding#names, Encoding.name_list and Encoding.aliases, as CRuby 4.0
   lists them: the names and aliases in CRuby's order (sp_encoding_names),
   then the special names, "locale" (UTF-8), "external" and "filesystem"
   (the default external) and "internal" (the default internal, when one is
   set) */
static const char *const sp_enc_special_names[] = { "locale", "external", "filesystem", "internal" };
static const char *sp_enc_special_target(int k) {
  return k == 0 ? "UTF-8" : k < 3 ? sp_enc_default_ext : sp_enc_default_int;
}
static sp_strelem sp_enc_name_elem(const char *n) {
  return sp_String_new_shared(sp_str_dup_external(n));
}
sp_StrArray *sp_encoding_names_of(sp_RbVal e) {
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  const char *n = e.tag == SP_TAG_ENCODING ? e.v.s : NULL;
  if (!n) return a;
  sp_StrArray_push_e(a, sp_enc_name_elem(n));
  for (int i = 0; sp_encoding_names[i][0]; i++)
    if (!strcmp(sp_encoding_names[i][1], n) && strcmp(sp_encoding_names[i][0], n))
      sp_StrArray_push_e(a, sp_enc_name_elem(sp_encoding_names[i][0]));
  for (int k = 0; k < 4; k++) {
    const char *t = sp_enc_special_target(k);
    if (t && !strcmp(t, n)) sp_StrArray_push_e(a, sp_enc_name_elem(sp_enc_special_names[k]));
  }
  return a;
}
sp_StrArray *sp_encoding_name_list(void) {
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; sp_encoding_names[i][0]; i++) sp_StrArray_push_e(a, sp_enc_name_elem(sp_encoding_names[i][0]));
  for (int k = 0; k < 4; k++) sp_StrArray_push_e(a, sp_enc_name_elem(sp_enc_special_names[k]));
  return a;
}
sp_StrStrHash *sp_encoding_aliases(void) {
  sp_StrStrHash *h = sp_StrStrHash_new();
  SP_GC_ROOT(h);
  for (int i = 0; sp_encoding_names[i][0]; i++) {
    if (!strcmp(sp_encoding_names[i][0], sp_encoding_names[i][1])) continue;
    const char *k = sp_str_dup_external(sp_encoding_names[i][0]);
    SP_GC_ROOT(k);
    sp_StrStrHash_set_e(h, k, sp_enc_name_elem(sp_encoding_names[i][1]));
  }
  for (int k = 0; k < 4; k++) {
    const char *t = sp_enc_special_target(k);
    if (!t) continue;
    const char *kn = sp_str_dup_external(sp_enc_special_names[k]);
    SP_GC_ROOT(kn);
    sp_StrStrHash_set_e(h, kn, sp_enc_name_elem(t));
  }
  return h;
}
/* force_encoding and encode use the same canonical destination tags. */
static int sp_encoding_mode(const char *name) {
  if (!name) return -1;
  if (!strcmp(name, "UTF-8")) return SP_STR_UTF8;
  if (!strcmp(name, "ASCII-8BIT")) return SP_STR_BINARY;
  if (!strcmp(name, "US-ASCII")) return SP_STR_US_ASCII;
  return -1;
}
int sp_force_encoding_mode(sp_RbVal enc) {
  sp_RbVal e = sp_encoding_find(enc);
  return sp_encoding_mode(e.tag == SP_TAG_ENCODING ? e.v.s : NULL);
}
/* The encoding a set_encoding argument names, of the two a String can
   have: 1 UTF-8, 3 US-ASCII (read as UTF-8, named as set), 2 ASCII-8BIT (nil is the default
   external, one of the two), -1 another encoding, -2 a "BOM|" one, 0 a name
   no encoding has. `*nm` is the name. */
static int sp_io_enc_side(sp_RbVal v, const char *s, const char **nm) {
  const char *n = NULL;
  if (!s) s = sp_rbval_string_bytes(v);
  if (s) {
    if (!strncasecmp(s, "BOM|", 4)) { *nm = s; return -2; }
    n = sp_encoding_canon(s);
    if (!n) { *nm = s; return 0; }
  }
  else if (v.tag == SP_TAG_NIL) n = sp_enc_default_ext_bin ? "ASCII-8BIT" : "UTF-8";
  else n = sp_encoding_find(v).v.s;   /* an Encoding, or CRuby's TypeError */
  *nm = n;
  if (!strcmp(n, "ASCII-8BIT")) return 2;
  if (!strcmp(n, "US-ASCII")) return 3;
  return !strcmp(n, "UTF-8") ? 1 : -1;
}
/* IO#set_encoding(ext [, int]), or "ext:int". The external encoding is the
   one a read with no length and getc answer (sp_File_reads_binary); a write
   puts out the String's bytes as they are, which is CRuby's write too
   unless the encoding is a third one. So UTF-8, US-ASCII and ASCII-8BIT
   work, and an internal encoding that asks for no conversion: nil, the
   external one, or any under ASCII-8BIT, which CRuby ignores. A third
   encoding, a conversion or a "BOM|" one is NotImplementedError: spinel has
   no third encoding to tag a read with or to transcode a write into, and
   does not strip a byte order mark. A name no encoding has is CRuby's
   warning, and stands for none, as in CRuby: an external one is then the
   default (UTF-8), or the internal one passed beside it, read as it is. */
sp_File *sp_File_set_encoding(sp_File *f, sp_RbVal ext, sp_RbVal in) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(ext); SP_GC_ROOT_RBVAL(in);
  SP_IO_OPEN(f);
  char eb[64];
  const char *es = NULL, *is = NULL, *en, *inn;
  const char *ext_name = sp_rbval_string_bytes(ext);
  const char *colon = ext_name && in.tag == SP_TAG_NIL ? strchr(ext_name, ':') : NULL;
  if (colon) {
    snprintf(eb, sizeof eb, "%.*s", (int)(colon - ext_name), ext_name);
    es = eb; is = colon + 1;
  }
  int e = sp_io_enc_side(ext, es, &en);
  if (e == 0 && !es && in.tag != SP_TAG_NIL) {
    fprintf(stderr, "warning: Unsupported encoding %s ignored\n", en);
    ext = in; in = sp_box_nil();
    e = sp_io_enc_side(ext, NULL, &en);
  }
  if (e == 0) { fprintf(stderr, "warning: Unsupported encoding %s ignored\n", en); e = 1; en = "UTF-8"; }
  if (e == -2)
    sp_raise_cls("NotImplementedError", sp_sprintf("IO#set_encoding to %s: spinel does not strip a byte order mark", en));
  if (e < 0)
    sp_raise_cls("NotImplementedError", sp_sprintf("IO#set_encoding to %s: spinel's Strings are UTF-8 or ASCII-8BIT", en));
  if (is || in.tag != SP_TAG_NIL) {
    int i = sp_io_enc_side(in, is, &inn);
    if (i == 0) fprintf(stderr, "warning: Unsupported encoding %s ignored\n", inn);
    else if (e != 2 && strcmp(inn, en))
      sp_raise_cls("NotImplementedError", sp_sprintf("IO#set_encoding converting reads from %s to %s: spinel does not transcode", en, inn));
  }
  f->ext_enc = (unsigned char)e;
  return f;
}
sp_RbVal sp_box_nullable_str(const char *v) { return sp_box_str_new(v); }
/* An opaque foreign/FFI pointer: boxed with SP_BUILTIN_FOREIGN_PTR so the
   collector skips it (it is not a sp_gc_alloc allocation). NULL -> nil. */
sp_RbVal sp_box_foreign_ptr(void *p) { return p ? sp_box_obj(p, SP_BUILTIN_FOREIGN_PTR) : sp_box_nil(); }
/* a compiled Regexp value (mrb_regexp_pattern *): untraced, program-lifetime */
sp_RbVal sp_box_regexp(void *p) { return p ? sp_box_obj(p, SP_BUILTIN_REGEX) : sp_box_nil(); }
sp_RbVal sp_box_sym_array(void *p)   { return sp_box_obj(p, SP_BUILTIN_SYM_ARRAY); }
sp_RbVal sp_box_ptr_array(void *p)   { return sp_box_obj(p, SP_BUILTIN_PTR_ARRAY); }
sp_RbVal sp_box_method(void *p)      { return sp_box_obj(p, SP_BUILTIN_METHOD); }
/* Complex / Rational are wider value types (two components); like sp_Range they
   heap-copy when crossing into a poly slot. No internal pointers, so no scan. */
sp_RbVal sp_box_complex(sp_Complex v) {
  sp_Complex *p = (sp_Complex *)sp_gc_alloc(sizeof(sp_Complex), NULL, NULL);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_COMPLEX);
}
sp_RbVal sp_box_rational(sp_Rational v) {
  sp_Rational *p = (sp_Rational *)sp_gc_alloc(sizeof(sp_Rational), NULL, NULL);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_RATIONAL);
}
/* Same heap-box rationale as sp_Range: sp_Time is 12+ bytes (tv_sec +
   tv_nsec), wider than sp_RbVal's 8-byte union. No internal pointers
   so no scanner is needed. */
sp_RbVal sp_box_timev(sp_Time v) {
  sp_Time *p = (sp_Time *)sp_gc_alloc(sizeof(sp_Time), NULL, NULL);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_TIME);
}
/* a NULL Time is nil (an optional parameter defaulting to nil, #11343) */
sp_RbVal sp_box_time(sp_Time *p) { return p ? sp_box_obj(p, SP_BUILTIN_TIME) : sp_box_nil(); }

static void sp_trange_scan(void *p) {
  sp_TimeRange *r = (sp_TimeRange *)p;
  if (r->first) sp_gc_mark(r->first);
  if (r->last) sp_gc_mark(r->last);
}
sp_TimeRange *sp_trange_new(sp_Time *first, sp_Time *last, sp_int excl) {
  SP_GC_ROOT(first); SP_GC_ROOT(last);
  sp_TimeRange *r = (sp_TimeRange *)sp_gc_alloc(sizeof(sp_TimeRange), NULL, sp_trange_scan);
  r->first = first; r->last = last; r->excl = excl ? 1 : 0;
  return r;
}
sp_RbVal sp_box_trange(sp_TimeRange *r) { return r ? sp_box_obj(r, SP_BUILTIN_TIME_RANGE) : sp_box_nil(); }
sp_RbVal sp_trange_begin_v(const sp_TimeRange *r) { return r->first ? sp_box_time(r->first) : sp_box_nil(); }
sp_RbVal sp_trange_end_v(const sp_TimeRange *r) { return r->last ? sp_box_time(r->last) : sp_box_nil(); }
/* first / last read an end CRuby's way: an open one is its RangeError, where begin / end answer nil */
sp_RbVal sp_trange_first_v(const sp_TimeRange *r) {
  if (!r->first) sp_raise_cls("RangeError", "cannot get the first element of beginless range");
  return sp_box_time(r->first);
}
sp_RbVal sp_trange_last_v(const sp_TimeRange *r) {
  if (!r->last) sp_raise_cls("RangeError", "cannot get the last element of endless range");
  return sp_box_time(r->last);
}
/* dup answers an unfrozen copy and clone one as frozen as the receiver, each a new object */
sp_TimeRange *sp_trange_copy(const sp_TimeRange *r, int keep_frozen) {
  SP_GC_ROOT(r);
  sp_TimeRange *n = sp_trange_new(r->first, r->last, r->excl);
  n->unfrozen = keep_frozen ? r->unfrozen : 1;
  return n;
}
/* to_a and count answer an endless Range CRuby's way before the iteration's TypeError */
sp_RbVal sp_trange_to_a(const sp_TimeRange *r) {
  if (!r->last) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  sp_trange_iterate_raise();
  return sp_box_nil();
}
sp_RbVal sp_trange_count(const sp_TimeRange *r) {
  if (!r->first || !r->last) return sp_box_float(HUGE_VAL);
  sp_trange_iterate_raise();
  return sp_box_nil();
}
void sp_trange_iterate_raise(void) { sp_raise_cls("TypeError", "can't iterate from Time"); }
void sp_trange_step_check_blk(const sp_TimeRange *r) {
  if (!r->first) sp_raise_cls("ArgumentError", "#step iteration for beginless ranges is meaningless");
}
void sp_trange_step_check(const sp_TimeRange *r) {
  if (!r->first) sp_raise_cls("ArgumentError", "#step for non-numeric beginless ranges is meaningless");
}
sp_bool sp_trange_step_more(const sp_TimeRange *r, const sp_Time *t) {
  if (!r->last) return 1;
  int c = sp_time_cmp(t, r->last);
  return r->excl ? c < 0 : c <= 0;
}
/* Whether the walk is still inside: up to the end for a positive step, down
   to it for a negative one (a descending Range), as CRuby walks both */
sp_bool sp_trange_step_on(const sp_TimeRange *r, const sp_Time *t, double secs) {
  if (!t) return 0;
  /* a step that cannot move still yields the begin of (t..t) once, as CRuby does */
  if (secs == 0 || secs != secs) return r->last && !r->excl && sp_time_cmp(t, r->last) == 0;
  if (!r->last) return 1;
  int c = sp_time_cmp(t, r->last);
  if (secs > 0) return r->excl ? c < 0 : c <= 0;
  return r->excl ? c > 0 : c >= 0;
}
/* The next Time, or NULL when it does not move: a step below a nanosecond
   lands on the same sp_Time, which CRuby's Rational subseconds would not */
sp_Time *sp_trange_step_next(const sp_TimeRange *r, const sp_Time *t, double secs) {
  /* the inclusive end is the last one: stepping past it could overflow (Infinity) */
  if (secs == 0 || secs != secs || (r->last && sp_time_cmp(t, r->last) == 0)) return NULL;
  sp_Time *n = sp_time_add_f(t, secs);
  return sp_time_cmp(n, t) == 0 ? NULL : n;
}
/* Range#min without iterating: the begin, nil for an empty Range */
sp_RbVal sp_trange_min_v(const sp_TimeRange *r) {
  if (!r->first) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
  if (r->last && sp_time_cmp(r->first, r->last) > (r->excl ? -1 : 0)) return sp_box_nil();
  return sp_box_time(r->first);
}
/* Range#max without iterating: the end of an inclusive Range, CRuby's
   TypeError for an exclusive one, which only iteration could answer */
sp_RbVal sp_trange_max_v(const sp_TimeRange *r) {
  if (r->excl) sp_raise_cls("TypeError", "can't iterate from Time");
  if (!r->last) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
  if (r->first && sp_time_cmp(r->first, r->last) > 0) return sp_box_nil();
  return sp_box_time(r->last);
}
sp_bool sp_trange_cover(const sp_TimeRange *r, const sp_Time *t) {
  if (!r || !t) return 0;
  if (r->first && sp_time_cmp(r->first, t) > 0) return 0;
  if (!r->last) return 1;
  int c = sp_time_cmp(t, r->last);
  return r->excl ? c < 0 : c <= 0;
}
/* a value that is no Time is never covered: Time#<=> answers nil for it */
sp_bool sp_trange_cover_poly(const sp_TimeRange *r, sp_RbVal v) {
  if (!r) return 0;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) return sp_trange_cover(r, (sp_Time *)v.v.p);
  return 0;
}
/* cover? alone also takes a Range: include?, member? and === answer false for one */
sp_bool sp_trange_cover_any(const sp_TimeRange *r, sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return sp_trange_cover_range(r, (sp_TimeRange *)v.v.p);
  return sp_trange_cover_poly(r, v);
}
/* Range#cover?(range), as CRuby's r_cover_range_p; the other's max, which
   it falls back on for an exclusive end, raises for Times and so answers no */
sp_bool sp_trange_cover_range(const sp_TimeRange *r, const sp_TimeRange *o) {
  if (r->first && !o->first) return 0;
  if (r->last && !o->last) return 0;
  if (o->first && o->last && sp_time_cmp(o->first, o->last) > (o->excl ? -1 : 0)) return 0;
  if (o->first && !sp_trange_cover(r, o->first)) return 0;
  if (!r->last) return 1;
  int cmp_end = sp_time_cmp(r->last, o->last);
  if (r->excl == o->excl) return cmp_end >= 0;
  if (r->excl) return cmp_end > 0;
  return cmp_end >= 0;
}
/* CRuby's empty_region_p: a begin past the end, or at an excluded end */
static int sp_trange_empty_region(const sp_Time *beg, const sp_Time *end, int excl) {
  if (!beg || !end) return 0;
  int less = sp_time_cmp(beg, end);
  return less > 0 || (excl && less == 0);
}
/* Range#overlap?, as CRuby's range_overlap */
sp_bool sp_trange_overlap(const sp_TimeRange *a, const sp_TimeRange *b) {
  if (sp_trange_empty_region(a->first, b->last, (int)b->excl)) return 0;
  if (sp_trange_empty_region(b->first, a->last, (int)a->excl)) return 0;
  if (a->first && b->first) { if (sp_time_cmp(a->first, b->first) == 0) return 1; }
  else if (!a->first && !b->first) return 1;
  if (sp_trange_empty_region(a->first, a->last, (int)a->excl)) return 0;
  if (sp_trange_empty_region(b->first, b->last, (int)b->excl)) return 0;
  return 1;
}
/* overlap? of a value known at run time: another Range of Times, any other
   Range overlaps nothing of Times (its ends do not compare), anything else
   is CRuby's TypeError */
sp_bool sp_trange_overlap_poly(const sp_TimeRange *a, sp_RbVal b) {
  if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME_RANGE && b.v.p) return sp_trange_overlap(a, (sp_TimeRange *)b.v.p);
  if (b.tag == SP_TAG_OBJ && (b.cls_id == SP_BUILTIN_RANGE || b.cls_id == SP_BUILTIN_FLOAT_RANGE || b.cls_id == SP_BUILTIN_STR_RANGE)) return 0;
  sp_raise_cls("TypeError", "wrong argument type (expected Range)");
  return 0;
}
static int sp_trange_end_eq(const sp_Time *a, const sp_Time *b) {
  if (!a || !b) return a == b;
  return a->tv_sec == b->tv_sec && a->tv_nsec == b->tv_nsec;
}
sp_bool sp_trange_eq(const sp_TimeRange *a, const sp_TimeRange *b) {
  if (!a || !b) return a == b;
  return a->excl == b->excl && sp_trange_end_eq(a->first, b->first) && sp_trange_end_eq(a->last, b->last);
}
sp_int sp_trange_hash(const sp_TimeRange *r) {
  sp_int h = r->excl ? 0x5bd1e995 : 0x1b873593;
  if (r->first) h = h * 31 + sp_time_hash(r->first);
  if (r->last) h = h * 31 + sp_time_hash(r->last);
  return h;
}
static const char *sp_trange_join(const sp_TimeRange *r, int inspect) {
  SP_GC_ROOT(r);
  const char *f = r->first ? (inspect ? sp_time_inspect_v(r->first) : sp_time_to_s_v(r->first)) : "";
  SP_GC_ROOT_STR(f);
  const char *l = r->last ? (inspect ? sp_time_inspect_v(r->last) : sp_time_to_s_v(r->last)) : "";
  SP_GC_ROOT_STR(l);
  /* CRuby's inspect writes the open ends as nil only when both are open */
  if (inspect && !r->first && !r->last) f = l = "nil";
  return sp_sprintf("%s%s%s", f, r->excl ? "..." : "..", l);
}
static void sp_orange_scan(void *p) {
  sp_ObjRange *r = (sp_ObjRange *)p;
  sp_mark_rbval(r->first);
  sp_mark_rbval(r->last);
  if (r->wbuf) sp_gc_mark(r->wbuf);
  sp_mark_rbval(r->wcur);
}
sp_ObjRange *sp_orange_new(sp_RbVal first, sp_RbVal last, sp_int excl) {
  SP_GC_ROOT_RBVAL(first); SP_GC_ROOT_RBVAL(last);
  sp_ObjRange *r = (sp_ObjRange *)sp_gc_alloc(sizeof(sp_ObjRange), NULL, sp_orange_scan);
  r->first = first; r->last = last; r->excl = excl ? 1 : 0;
  return r;
}
sp_RbVal sp_box_orange(sp_ObjRange *r) { return r ? sp_box_obj(r, SP_BUILTIN_OBJ_RANGE) : sp_box_nil(); }
sp_RbVal sp_orange_first(const sp_ObjRange *r) {
  if (r->first.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the first element of beginless range");
  return r->first;
}
sp_RbVal sp_orange_last(const sp_ObjRange *r) {
  if (r->last.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the last element of endless range");
  return r->last;
}
sp_ObjRange *sp_orange_copy(const sp_ObjRange *r, int keep_frozen) {
  SP_GC_ROOT(r);
  sp_ObjRange *n = sp_orange_new(r->first, r->last, r->excl);
  n->unfrozen = keep_frozen ? r->unfrozen : 1;
  return n;
}
const char *sp_poly_to_s(sp_RbVal v);
const char *sp_poly_inspect(sp_RbVal v);
static const char *sp_orange_join(const sp_ObjRange *r, int inspect) {
  SP_GC_ROOT(r);
  int fo = r->first.tag == SP_TAG_NIL, lo = r->last.tag == SP_TAG_NIL;
  const char *f = fo ? "" : inspect ? sp_poly_inspect(r->first) : sp_poly_to_s(r->first);
  SP_GC_ROOT_STR(f);
  const char *l = lo ? "" : inspect ? sp_poly_inspect(r->last) : sp_poly_to_s(r->last);
  SP_GC_ROOT_STR(l);
  if (inspect && fo && lo) f = l = "nil";
  return sp_sprintf("%s%s%s", f, r->excl ? "..." : "..", l);
}
const char *sp_orange_to_s(const sp_ObjRange *r) { return sp_orange_join(r, 0); }
const char *sp_orange_inspect(const sp_ObjRange *r) { return sp_orange_join(r, 1); }
const char *sp_trange_to_s(const sp_TimeRange *r) { return sp_trange_join(r, 0); }
const char *sp_trange_inspect(const sp_TimeRange *r) { return sp_trange_join(r, 1); }
sp_RbVal sp_trange_send(sp_TimeRange *r, const char *n, int argc, sp_RbVal a0) {
  SP_GC_ROOT(r);
  if (argc == 0) {
    if (!strcmp(n, "begin")) return sp_trange_begin_v(r);
    if (!strcmp(n, "first")) return sp_trange_first_v(r);
    if (!strcmp(n, "end")) return sp_trange_end_v(r);
    if (!strcmp(n, "last")) return sp_trange_last_v(r);
    if (!strcmp(n, "min")) return sp_trange_min_v(r);
    if (!strcmp(n, "max")) return sp_trange_max_v(r);
    if (!strcmp(n, "exclude_end?")) return sp_box_bool(r->excl != 0);
    if (!strcmp(n, "to_s")) return sp_box_str_new(sp_trange_to_s(r));
    if (!strcmp(n, "inspect")) return sp_box_str_new(sp_trange_inspect(r));
    if (!strcmp(n, "hash")) return sp_box_int(sp_trange_hash(r));
    if (!strcmp(n, "frozen?")) return sp_box_bool(!r->unfrozen || sp_gc_is_frozen((void *)r));
    if (!strcmp(n, "to_a") || !strcmp(n, "entries")) return sp_trange_to_a(r);
    if (!strcmp(n, "count")) return sp_trange_count(r);
    if (!strcmp(n, "size") || !strcmp(n, "each") || !strcmp(n, "sum")) { sp_trange_iterate_raise(); return sp_box_nil(); }
  }
  if (argc == 1) {
    /* min(n) / max(n) take elements, which iterates */
    if (!strcmp(n, "min") || !strcmp(n, "max")) { sp_trange_iterate_raise(); return sp_box_nil(); }
    if (!strcmp(n, "cover?")) return sp_box_bool(sp_trange_cover_any(r, a0));
    if (!strcmp(n, "include?") || !strcmp(n, "member?") || !strcmp(n, "==="))
      return sp_box_bool(sp_trange_cover_poly(r, a0));
    if (!strcmp(n, "overlap?")) return sp_box_bool(sp_trange_overlap_poly(r, a0));
    if (!strcmp(n, "==") || !strcmp(n, "eql?"))
      return sp_box_bool(a0.tag == SP_TAG_OBJ && a0.cls_id == SP_BUILTIN_TIME_RANGE && sp_trange_eq(r, (sp_TimeRange *)a0.v.p));
  }
  sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of Range", n));
  return sp_box_nil();
}
sp_Time *sp_file_mtime(const char *path) { return sp_time_ref(sp_filev_mtime(path)); }
sp_Time *sp_file_atime(const char *path) { return sp_time_ref(sp_filev_atime(path)); }
sp_Time *sp_file_ctime(const char *path) { return sp_time_ref(sp_filev_ctime(path)); }
sp_Time *sp_file_birthtime(const char *path) { return sp_time_ref(sp_filev_birthtime(path)); }
sp_Time *sp_stat_handle_time(sp_File *f, sp_int kind) { return sp_time_ref(sp_statv_handle_time(f, kind)); }
/* Boxing for the unboxed sp_Tms value (a rescue expression merges it into a
   nullable slot, #3132): heap-copy like sp_box_frange. */
sp_RbVal sp_box_tms(sp_Tms v) {
  sp_Tms *p = (sp_Tms *)sp_gc_alloc(sizeof(sp_Tms), NULL, NULL);
  *p = v;
  return sp_box_obj(p, SP_BUILTIN_TMS);
}
sp_RbVal sp_box_openstruct(sp_OpenStruct *o){ return sp_box_obj(o, SP_BUILTIN_OPENSTRUCT); }

/* ---- More cold String/StrArray ops -- relocated from spinel_rt.h. ---- */
#include "sp_re.h"   /* mrb_regexp_pattern/spinel_re_exec for sp_str_re_match_p_at */

/* respond_to? on a poly value that turns out to hold a BUILTIN. The compile
   time fold emits a cls_id check against the user classes defining the name,
   which necessarily answers false for a builtin member of the union -- yet
   Array really does respond to :each. Answer the core builtin surface here,
   keyed off the runtime class name so every Array variant shares one list.
   Deliberately conservative: an unlisted name answers false rather than
   guessing, which is also what an undispatchable method would do. */
sp_bool sp_str_in_list(const char *m, const char *const *list) {
  for (int i = 0; list[i]; i++) if (strcmp(m, list[i]) == 0) return 1;
  return 0;
}
/* String#index / #rindex return a boxed nil for not-found, boxed
   int for found. Issue #532: typed-int slot can't represent CRuby's
   nil-vs-real-index distinction in-band; widening the result type
   to sp_RbVal at the call site lets `pos.nil?` and `puts pos.inspect`
   work via the standard poly-tag dispatch. The -1 sentinel comes
   from the underlying sp_str_*_index helpers; we widen here at the
   boxing layer so existing call sites that want the raw int still
   work via `sp_str_index` directly. */
sp_RbVal sp_str_index_poly(const char *s, const char *sub) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sub); sp_int n = sp_str_index(s, sub); return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_str_index_from_poly(const char *s, const char *sub, sp_int start) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sub); sp_int n = sp_str_index_from(s, sub, start); return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_str_rindex_poly(const char *s, const char *sub) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(sub); sp_int n = sp_str_rindex(s, sub); return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_PolyArray *sp_str_lines_poly(const char *s) {SP_GC_ROOT_STR(s);
  sp_StrArray *ls = sp_str_lines(s); SP_GC_ROOT(ls);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  if (ls) {
    sp_int len = sp_StrArray_length(ls);
    for (sp_int i = 0; i < len; i++) {
      sp_PolyArray_push(a, SP_SEBOX(sp_StrArray_get_e(ls, i)));
    }
  }
  return a;
}
/* String#match?(/re/, pos) -- pos is a codepoint index (CRuby semantics),
   unlike Regexp#match?(str, pos) which uses byte offset. Convert the
   codepoint index to a byte offset before dispatching to spinel_re_exec. */
sp_bool sp_str_re_match_p_at(mrb_regexp_pattern *pat, const char *str, sp_int cpos) {SP_GC_ROOT_STR(str);
  sp_int cl = sp_str_length(str);
  if (cpos < 0) cpos += cl;
  if (cpos < 0 || cpos > cl) return FALSE;
  sp_re_check_subject(pat, str);
  size_t boff = sp_utf8_byte_offset(str, cpos);
  /* the subject's own length and mode, as sp_re_match_p reads them: strlen
     stopped at an embedded NUL, and a binary subject matched as UTF-8 */
  int64_t slen = (int64_t)sp_str_byte_len(str);
  int caps[2];
  return sp_re_exec_ck(pat, str, slen, (sp_int)boff, caps, 2, sp_str_is_binary(str)) > 0;
}
/* sub looks up a slice of the subject, keeping its seven-bit coderange.
   gsub constructs each key from the matched bytes. A literal pattern
   can serve as the key unless a byte translation left it with a
   coderange different from the one the matched bytes would have. */
static const char *sp_sub_hash_key(const char *str, const char *pat, size_t start, size_t len, int global) {
  int keep = !global && sp_str_is_ascii7(str);
  int tagged = pat && sp_str_is_ascii7(pat);
  if (!sp_str_valid_nonascii(pat) &&
      ((keep == tagged && (!pat || sp_str_is_binary(str) == sp_str_is_binary(pat))) ||
       sp_bytes_all_ascii(str + start, len))) return pat;
  if (keep) return sp_str_substr(str, (sp_int)start, (sp_int)len);
  return sp_str_bin_like(str, (char *)sp_str_from_bytes(str + start, len));
}
/* Issue #910: sub(string, hash) -- literal-substring pattern
   with a hash replacement. Replaces only the first match. */
const char *sp_str_sub_str_str_hash(const char *str, const char *pat, sp_StrStrHash *h) {SP_GC_ROOT_STR(pat);SP_GC_ROOT(h);SP_GC_ROOT_STR(str);
  if (!pat) sp_re_nil_pattern();
  if (!str) return str;
  size_t slen = sp_str_byte_len(str), plen = sp_str_byte_len(pat);
  const char *found = sp_bytestr(str, slen, pat, plen);
  if (!found) { if (sp_re_track_last) sp_re_clear_last_match(); return str; }
  sp_re_sub_matched = 1;
  size_t before = (size_t)(found - str);
  if (sp_re_track_last) sp_re_set_lit_match(str, (sp_int)before, (sp_int)(before + plen));
  const char *key = sp_sub_hash_key(str, pat, before, plen, 0);
  SP_GC_ROOT_STR(key);
  const char *rep = (h && sp_StrStrHash_has_key(h, key)) ? sp_StrStrHash_get(h, key) : &("\xff" "")[1];
  size_t rlen = sp_str_byte_len(rep);
  size_t rest = slen - before - plen;
  size_t total = before + rlen + rest;
  char *out = sp_str_alloc_raw(total + 1);
  memcpy(out, str, before);
  memcpy(out + before, rep, rlen);
  memcpy(out + before + rlen, found + plen, rest);
  sp_str_bin_cat_like(str, rep, out);
  out[total] = 0;
  sp_str_set_len(out, total);
  return out;
}
/* gsub(string, hash): every occurrence of the literal pattern replaced by
   the hash's value for it ("" when absent or nil), $~ the last occurrence.
   An empty pattern matches at every character boundary -- every byte of a
   binary String -- as CRuby's does. */
const char *sp_str_gsub_str_str_hash(const char *str, const char *pat, sp_StrStrHash *h) {SP_GC_ROOT_STR(pat);SP_GC_ROOT(h);SP_GC_ROOT_STR(str);
  if (!pat) sp_re_nil_pattern();
  if (!str) return str;
  size_t slen = sp_str_byte_len(str), plen = sp_str_byte_len(pat);
  const char *first = plen ? sp_bytestr(str, slen, pat, plen) : str;
  if (!first) { if (sp_re_track_last) sp_re_clear_last_match(); return str; }
  const char *key = sp_sub_hash_key(str, pat, (size_t)(first - str), plen, 1);
  SP_GC_ROOT_STR(key);
  const char *rep = (h && sp_StrStrHash_has_key(h, key)) ? sp_StrStrHash_get(h, key) : &("\xff" "")[1];
  if (!rep) rep = &("\xff" "")[1];
  SP_GC_ROOT_STR(rep);
  size_t rlen = sp_str_byte_len(rep), n = 0;
  int bin = sp_str_is_binary(str);
  if (plen == 0) { for (size_t i = 0; i < slen; i++) if (bin || ((unsigned char)str[i] & 0xC0) != 0x80) n++; n++; }
  else for (const char *q = first; q; q = sp_bytestr(q + plen, slen - (size_t)(q + plen - str), pat, plen)) n++;
  sp_re_sub_matched = 1;
  size_t total = slen + n * rlen - (plen ? n * plen : 0);
  char *out = sp_str_alloc_raw(total + 1);
  /* the answer is held across `$~`'s allocations at the end */
  SP_GC_ROOT_STR(out);
  size_t o = 0, last = 0;
  if (plen == 0) {
    for (size_t i = 0; i < slen; i++) {
      if (bin || ((unsigned char)str[i] & 0xC0) != 0x80) { memcpy(out + o, rep, rlen); o += rlen; last = i; }
      out[o++] = str[i];
    }
    memcpy(out + o, rep, rlen); o += rlen; last = slen;
  }
  else {
    const char *p = str;
    for (const char *q = sp_bytestr(p, slen, pat, plen); q; q = sp_bytestr(p, slen - (size_t)(p - str), pat, plen)) {
      memcpy(out + o, p, (size_t)(q - p)); o += (size_t)(q - p);
      memcpy(out + o, rep, rlen); o += rlen;
      last = (size_t)(q - str);
      p = q + plen;
    }
    memcpy(out + o, p, slen - (size_t)(p - str)); o += slen - (size_t)(p - str);
  }
  out[o] = 0;
  sp_str_set_len(out, o);
  if (sp_re_track_last) sp_re_set_lit_match(str, (sp_int)last, (sp_int)(last + plen));
  return sp_str_bin_cat_like(str, rep, out);
}
/* Array#sum with a String initial value: concatenation fold ("abc" from
   ["a","b","c"].sum("")), CRuby's + on each element. */
const char *sp_StrArray_sum_str(sp_StrArray *a, const char *init) {SP_GC_ROOT(a);SP_GC_ROOT_STR(init);
  size_t n = init ? sp_str_byte_len(init) : 0;
  if (a) for (sp_int i = 0; i < a->len; i++) if (a->data[i]) {
    size_t len = sp_str_byte_len(SP_SEB(a->data[i]));
    if (len > SIZE_MAX - n) sp_oom_die();
    n += len;
  }
  char *r = sp_str_alloc(n); size_t o = 0;
  if (init) { o = sp_str_byte_len(init); memcpy(r, init, o); }
  int st = init ? sp_str_encoding_mode_of(init) : SP_STR_UTF8;
  if (a) for (sp_int i = 0; i < a->len; i++) if (a->data[i]) {
    const char *e = a->data[i]->data;
    size_t l = sp_str_byte_len(e);
    st = sp_str_enc_step(st, r, o, e, l, sp_str_encoding_mode_of(e));
    memcpy(r + o, e, l); o += l;
  }
  r[o] = 0; sp_str_set_len(r, o);
  return st == SP_STR_UTF8 ? r : sp_str_apply_encoding(r, st);
}
sp_RbVal sp_StrArray_uniq_bangq(sp_StrArray *a) {SP_GC_ROOT(a);
  if (!a) return sp_box_nil();
  sp_int n = a->len;
  sp_StrArray_uniq_bang(a);
  return a->len != n ? sp_box_str_array(a) : sp_box_nil();
}
/* Array#join for float arrays -- each element via the Ruby-faithful
   sp_float_to_s ("1.0", not "1"). Mirrors sp_IntArray_join exactly: build in a
   malloc buffer, return an sp_str_alloc'd copy. (Not sp_String#data, whose owner
   isn't GC-rooted across the return.) sp_float_to_s's result is copied
   immediately, before the next call can reuse its buffer. */
sp_bool sp_StrArray_eq(sp_StrArray*a,sp_StrArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);if(!a||!b)return a==b;if(a->len!=b->len)return FALSE;for(sp_int i=0;i<a->len;i++)if(!sp_str_eq(SP_SEB(a->data[i]),SP_SEB(b->data[i])))return FALSE;return TRUE;}

/* ---- Complex ops / class-frozen bitmap -- relocated from spinel_rt.h. ---- */

/* An Integer-classed (fl bit clear) whole component boxes as an Integer;
   anything else keeps the Float class. The INTPTR guard mirrors
   sp_complex_mag: casting an out-of-range double to sp_int is UB. */
sp_RbVal sp_complex_comp_v(sp_float v, int is_f) {
  /* An Integer part is an Integer whatever its size: an Integer when it
     fits the slot, else a Bignum (the part past 2**63 after a product, or
     past 2**31 on a 32-bit build), never the Float that holds it. The range
     test comes before any cast, since a cast out of range is undefined. */
  if (!is_f && isfinite(v) && v == floor(v)) {
    if (v >= -9223372036854775808.0 && v < 9223372036854775808.0) return sp_box_i64((int64_t)v);
    return sp_box_bigint(sp_bigint_new_double(v));
  }
  return sp_box_float(v);
}
/* See sp_format.h */
sp_RbVal sp_complex_part_box(sp_Complex z, int im) {
  sp_int i = 0; sp_float f = 0; sp_Rational r = { 0, 1 };
  int k = sp_complex_part(z, im, &i, &f, &r);
  return k == 0 ? sp_box_int(i) : k == 1 ? sp_box_float(f) : sp_box_rational(r);
}
/* CRuby Complex#abs: with an exact zero part, the other part's magnitude
   (a Float where either part is one); hypot is always a Float. #abs2 is
   re * re + im * im by kind. */
sp_RbVal sp_complex_abs_v(sp_Complex a) {
  int fl = sp_complex_re_is_f(a) || sp_complex_im_is_f(a);
  sp_float re = sp_complex_re_f(a), im = sp_complex_im_f(a);
  if (!fl && (im == 0 || re == 0)) {
    sp_Complex c = a;
    if (im != 0) { c.re = a.im; c.re_den = a.im_den; c.fl = (unsigned char)((a.fl & SP_CPLX_IM_R) ? SP_CPLX_RE_R : 0); }
    c.im.i = 0; c.fl &= SP_CPLX_RE_R;
    if (sp_complex_re_f(c) < 0) c = sp_complex_neg(c);
    return sp_complex_re_box(c);
  }
  return sp_box_float(sp_complex_abs(a));
}
sp_RbVal sp_complex_abs2_v(sp_Complex a) {
  if (a.fl == (SP_CPLX_RE_F | SP_CPLX_IM_F)) return sp_box_float(a.re.f * a.re.f + a.im.f * a.im.f);
  return sp_complex_re_box(sp_complex_abs2_c(a));
}
unsigned char *(*sp_rtclass_frozen_fn)(sp_int id);
sp_int (*sp_obj_rtclass_fn)(sp_RbVal v);

/* Keep the common case direct. Builtins have negative ids and singleton
   classes occupy separate ranges. Key the remaining slots by the full id
   so a large program class can neither alias a builtin nor lose a freeze.
   Entries only ever become frozen and live for the process. */
static unsigned char sp_frozen_classes[4096];
typedef struct sp_FrozenClass {
  sp_int id;
  struct sp_FrozenClass *next;
} sp_FrozenClass;
static sp_FrozenClass *sp_frozen_extra[256];

static sp_bool sp_class_freeze_state(sp_int id, int set) {
  if (id == SP_CLASS_NIL_ID || id == SP_CLASS_BY_NAME) return 0;
  unsigned char *slot = NULL;
  if (id >= 0 && id < (sp_int)sizeof sp_frozen_classes) slot = &sp_frozen_classes[id];
  else if (sp_rtclass_id_p(id)) {
    unsigned char *(*rf)(sp_int) = SP_ATOMIC_LOAD(&sp_rtclass_frozen_fn, __ATOMIC_ACQUIRE);
    if (rf) slot = rf(id);
  }
  if (slot) {
    if (set) SP_ATOMIC_STORE(slot, 1, __ATOMIC_RELEASE);
    return SP_ATOMIC_LOAD(slot, __ATOMIC_ACQUIRE);
  }
  sp_FrozenClass **bucket = &sp_frozen_extra[id & 255];
  sp_FrozenClass *head = SP_ATOMIC_LOAD(bucket, __ATOMIC_ACQUIRE);
  for (;;) {
    for (sp_FrozenClass *p = head; p; p = p->next) if (p->id == id) return 1;
    if (!set) return 0;
    sp_FrozenClass *entry = malloc(sizeof *entry);
    if (!entry) sp_oom_die();
    *entry = (sp_FrozenClass){ id, head };
    if (SP_ATOMIC_CAS(bucket, &head, entry, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 1;
    free(entry);
  }
}
void sp_class_freeze_id(sp_int cls_id) {
  sp_class_freeze_state(cls_id, 1);
}
sp_bool sp_class_frozen_id(sp_int cls_id) {
  /* Freezing a class freezes its singleton class too, in that direction only. */
  return sp_class_freeze_state(cls_id, 0) ||
         (sp_sclass_id_p(cls_id) && sp_class_freeze_state(sp_sclass_base_id(cls_id), 0));
}
#ifdef SP_THREADS
#include <pthread.h>
#endif
/* See sp_alloc.h. A named class keeps its slot for the run; the names past
   the last slot share slot 0. */
sp_int sp_class_civ_slot(sp_Class k, sp_int nb) {
  static char *names[SP_CIV_NAMED_SLOTS];
  static int n;
  if (k.name) {
    sp_int slot = 0;
#ifdef SP_THREADS
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    sp_mutex_rt_lock(&lock);
#endif
    int i = 0;
    while (i < n && strcmp(names[i], k.name) != 0) i++;
    if (i < n) slot = nb + i;
    else if (n < SP_CIV_NAMED_SLOTS) {
      size_t len = strlen(k.name) + 1;
      char *d = (char *)malloc(len);
      if (d) {
        memcpy(d, k.name, len);
        names[n] = d;
        slot = nb + n++;
      }
    }
#ifdef SP_THREADS
    sp_mutex_rt_unlock(&lock);
#endif
    return slot;
  }
  return k.cls_id < 0 && k.cls_id > -nb ? -k.cls_id : 0;
}

/* ---- Round helpers / typed-array frozen-check / IO.pipe / sysopen --
   relocated from spinel_rt.h. ---- */

/* Float#round(half:) tie-breaking: :even is banker's rounding (rint under
   the default FE_TONEAREST), :down rounds ties toward zero. (:up is the
   plain round().) */
sp_float sp_round_half_even(sp_float x) { return rint(x); }
sp_float sp_round_half_down(sp_float x) { return x >= 0 ? ceil(x - 0.5) : floor(x + 0.5); }
/* Frozen flag of a builtin array, matching what sp_*Array_splice check (the
   struct field, which the promote path would otherwise bypass by building a new
   array, and which lets us check frozen up front before any GC root is live). */
int sp_typed_arr_frozen(sp_RbVal v) { v = sp_arr_res(v);
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY: return ((sp_IntArray *)v.v.p)->frozen;
    case SP_BUILTIN_FLT_ARRAY: return ((sp_FloatArray *)v.v.p)->frozen;
    case SP_BUILTIN_STR_ARRAY: return ((sp_StrArray *)v.v.p)->frozen;
    case SP_BUILTIN_POLY_ARRAY: return ((sp_PolyArray *)v.v.p)->frozen;
    case SP_BUILTIN_PTR_ARRAY: return (int)((sp_PtrArray *)v.v.p)->frozen;
    default: return 0;
  }
}
/* IO.pipe -> [reader, writer] handles (#2815) */
sp_PolyArray *sp_io_pipe(void) {
  int fds[2];
  sp_io_pipe_or_raise(fds);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_obj(sp_io_pipe_reader(fds[0]), SP_BUILTIN_IO));
  sp_PolyArray_push(a, sp_box_obj(sp_io_pipe_writer(fds[1]), SP_BUILTIN_IO));
  return a;
}
/* A descriptor the runtime holds for itself, which IO.for_fd refuses as CRuby
   does its own: a close would stop the scheduler or the trap thread, and
   their bytes would go to the file that takes the number. */
int (*sp_fd_owned_fn)(int);   /* Fluxpinel's own, or NULL */
static int sp_fd_owned(int fd) {   /* -1: not open */
  if (fd < 0) return -1;
  int own = 0;
#ifdef SP_THREADS
  extern int sp_sched_owns_fd(int fd);
  if (fd == sp_sig_wake[0] || fd == sp_sig_wake[1]) return 1;
  own = sp_sched_owns_fd(fd);
#else
  if (fcntl(fd, F_GETFD) < 0) own = -1;
#endif
  return own ? own : sp_fd_owned_fn && sp_fd_owned_fn(fd);
}
void sp_io_check_fd(int fd) {
  int own = sp_fd_owned(fd);
  if (own > 0) sp_raise_cls("ArgumentError", "The given fd is not accessible because RubyVM reserves it");
  /* (one of the runtime's on its way up, sp_fd_up, has left the number since) */
  if (own < 0) sp_raise_cls("Errno::EBADF", "Bad file descriptor");
}
/* IO.for_fd(fd, mode): wrap a descriptor the program already owns. autoclose
   false leaves the fd open when the handle is collected, which is the point of
   the call -- the fd usually belongs to something else. */
sp_File *sp_io_for_fd(sp_int fd, const char *mode, sp_bool autoclose) {SP_GC_ROOT_STR(mode);
  if (fd < 0 || fcntl((int)fd, F_GETFD) < 0)
    sp_raise_cls("Errno::EBADF", "Bad file descriptor");
  sp_io_check_fd((int)fd);
  /* No mode given: derive it from the descriptor's own access mode, as
     CRuby does -- the old fixed "r" default made fdopen fail outright on a
     write-only fd (a sysopen'd O_WRONLY FIFO, #4208). */
  /* The derived mode must be a marked literal: sp_io_fdopen_ex keeps the
     pointer as f->mode and the collector reads its marker byte for as long
     as the handle lives, so a stack buffer here was a dangling pointer once
     this frame returned (seen as heap corruption under SPINEL_GC_MINOR=0). */
  if (!mode || !*mode) mode = sp_io_fd_mode((int)fd);
  /* fdopen and binmode? read only the access part. A lowercase b in
     "r:binary" belongs to the encoding name. */
  int enc = -1;
  const char *ext = strchr(mode, ':');
  if (ext) {
    if (ext == mode) sp_raise_cls("ArgumentError", sp_sprintf("invalid access mode %s", mode));
    enc = sp_io_mode_ext_enc(ext + 1);
    mode = sp_str_from_bytes(mode, (size_t)(ext - mode));
  }
  /* autoclose:false wraps a dup(2) of the fd: close/fin then flush and
     close only the dup, and the caller's descriptor stays open -- the
     no_autoclose flag alone was set and never read, so io.close closed the
     fd anyway (#4208). #fileno still answers the caller's own fd. The dup
     shares the file description, so offset and status flags stay one. */
  int d = (int)fd;
  if (!autoclose) {
    d = dup(d);
    if (d < 0 && errno != EBADF) sp_raise_cls("SystemCallError", sp_sprintf("dup(2) failed for fd %d", (int)fd));
    /* (asked again: the runtime may have opened one on the number since) */
    if (d < 0 || sp_fd_owned((int)fd)) {
      if (d >= 0) close(d);
      sp_io_check_fd((int)fd);
      sp_raise_cls("Errno::EBADF", "Bad file descriptor");
    }
  }
  sp_File *f = sp_io_fdopen_ex(d, *mode ? mode : SPL("r"), !autoclose);
  if (f) {
    if (!autoclose) { f->no_autoclose = 1; f->fno_plus1 = (int)fd + 1; }
    if (enc >= 0) f->ext_enc = (unsigned char)enc;
    sp_io_take_own_buf(f);
  }
  return f;
}

/* File.new(fd [, mode] [, path:, autoclose:]): IO.for_fd's handle, whose
   #path is the path: given (nil without one), as CRuby's File.new of a
   descriptor answers -- Tempfile.create(anonymous: true) names its unlinked
   file "#{tmpdir}/" this way. */
sp_File *sp_File_for_fd_path(sp_int fd, const char *mode, sp_bool autoclose, const char *path) {
  if (path) path = sp_str_keep(path);   /* (a copy of a live payload, as File.open's) */
  SP_GC_ROOT_STR(path);
  sp_File *f = sp_io_for_fd(fd, mode, autoclose);
  if (!f) return f;
  if (path) { sp_gc_wb(f); f->path = path; }
  f->is_file = path && !path[0] ? 2 : 1;   /* 2 preserves an explicit empty path. */
  return f;
}

/* The readiness family and IO.select both run on select(2), which is what
   CRuby's IO.select is: its exceptfds set is the only portable spelling of
   "priority". poll(2)'s POLLPRI is not -- macOS raises it for ordinary readable
   data on a pipe, so a pipe carrying "x" reported itself priority-readable.
   `kind` is 0 read / 1 write / 2 priority / 3 read|write, kept numeric so the
   generated TU does not have to pull in the flag headers. A negative timeout
   blocks. Each answers the handle itself when ready and nil on timeout. */
static void sp_io_sel_timeout(double timeout, struct timeval *tv, struct timeval **tvp) {
  if (timeout < 0) { *tvp = NULL; return; }
  tv->tv_sec = (time_t)timeout;
  double rem = (timeout - (double)tv->tv_sec) * 1000000.0;
  suseconds_t usec = rem > 0.0 ? (suseconds_t)ceil(rem) : 0;
  if (usec >= 1000000) { tv->tv_sec++; usec = 0; }
  tv->tv_usec = usec;
  *tvp = tv;
}
static double sp_io_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}
static double sp_io_left(double until, int *capped) {
  double left = until - sp_io_now();
  *capped = left > 86400.0;
  return left > 86400.0 ? 86400.0 : left > 0.0 ? left : 0.0;
}
/* After EINTR: runs the traps delivered meanwhile (sp_sig_after_wait), and
   returns what is left of the timeout once they are done. */
static double sp_io_trap_left(double timeout, double until) {
  sp_sig_after_wait();
  if (timeout < 0.0) return -1.0;
  double rest = until - sp_io_now();
  return rest > 0.0 ? rest : 0.0;
}
/* Milliseconds for poll(2): negative blocks, 0 peeks, and a positive fraction
   rounds up to at least 1 ms. */
static int sp_io_poll_ms(double t) {
  if (t < 0.0) return -1;
  if (t == 0.0) return 0;
  int ms = (int)ceil(t * 1000.0);
  return ms < 1 ? 1 : ms;
}
/* poll(2) and select(2) for at most `timeout` seconds (negative: no limit),
   a day at a time. After EINTR each returns -1 with errno EINTR and stores
   the deadline, on the monotonic clock, in *until. The caller then waits
   again for sp_io_trap_left, as sp_sleep_plain does; a trap proc can raise,
   or close the IO. */
static int sp_io_poll_timed(struct pollfd *pfs, nfds_t n, double timeout, double *until_out) {
  double until = timeout > 0.0 ? sp_io_now() + timeout : 0.0;
  for (;;) {
    int capped = 0;
    double t = timeout < 0.0 ? -1.0 : timeout == 0.0 ? 0.0 : sp_io_left(until, &capped);
    int r = SP_SIG_BLOCKING(poll(pfs, n, sp_io_poll_ms(t)));
    if (r == 0 && capped) continue;
    *until_out = until;
    return r;
  }
}
static int sp_io_select_timed(int nfds, fd_set *rs, fd_set *ws, fd_set *es, double timeout, double *until_out) {
  double until = timeout > 0.0 ? sp_io_now() + timeout : 0.0;
  fd_set r0 = *rs, w0 = *ws, e0 = *es;
  for (;;) {
    int capped = 0;
    struct timeval tv, *tvp;
    double t = timeout < 0.0 ? -1.0 : timeout == 0.0 ? 0.0 : sp_io_left(until, &capped);
    sp_io_sel_timeout(t, &tv, &tvp);
    int r = SP_SIG_BLOCKING(select(nfds, rs, ws, es, tvp));
    if (r == 0 && capped) { *rs = r0; *ws = w0; *es = e0; continue; }
    *until_out = until;
    return r;
  }
}
#ifdef SP_THREADS
/* Under the threaded runtime a timed single-fd wait parks the green thread
   (sp_sched_wait_io_timeout) instead of sitting in select(2): select blocks
   the OS worker for the whole timeout, and once every worker is pinned by a
   waiter the thread that would make the fd ready cannot run, so every waiter
   times out. Priority (exceptfds) stays on select -- poll's POLLPRI is not the
   same thing (see below) -- and so does a zero timeout, which is a peek. */
static short sp_io_park_events(sp_int kind) {
  return kind == 0 ? POLLIN : kind == 1 ? POLLOUT : kind == 3 ? (POLLIN | POLLOUT) : 0;
}
#endif
/* One wait of sp_io_wait_events. After EINTR it sets *intr and leaves the
   deadline in *until, and sp_io_wait_events runs the traps and waits again. */
static sp_File *sp_io_wait_events_pass(sp_File *f, double timeout, sp_int kind, int *intr, double *until) {
  SP_IO_OPEN(f);
  int fd = sp_io_readiness_fd(f, NULL);
#ifdef SP_THREADS
  if (sp_io_park_events(kind) && timeout != 0.0) {
    extern int sp_sched_wait_io_timeout_unless(int, short, double, const unsigned char *);
    int ready = sp_sched_wait_io_timeout_unless(fd, sp_io_park_events(kind), timeout, &f->closed);
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
      sp_raise_cls("IOError", "stream closed in another thread");
    return ready ? f : NULL;
  }
#endif
  /* Readiness on ONE descriptor is a poll, not a select. select(2) cannot name
     a descriptor at or past FD_SETSIZE, and the range check that enforced that
     stood in FRONT of the park above -- which polls and has no such bound --
     so a wait on fd 1024 raised instead of waiting. A server with two
     descriptors per connection lost every connection past ~450, silently,
     because the thread died before it could close the socket (#4314).
     PRIORITY (kind 2) stays on select: poll's POLLPRI is not the same thing,
     and reports readiness on macOS where select does not. */
  if (kind != 2) {
    struct pollfd pf;
    pf.fd = fd; pf.revents = 0;
    pf.events = (short)((kind == 0 || kind == 3 ? POLLIN : 0) |
                        (kind == 1 || kind == 3 ? POLLOUT : 0));
    int n = sp_io_poll_timed(&pf, 1, timeout, until);
    if (n < 0 && errno == EINTR) { *intr = 1; return NULL; }
    if (n < 0) sp_raise_cls("IOError", "select failed");
    return n > 0 ? f : NULL;
  }
  if (fd >= FD_SETSIZE) sp_raise_cls("IOError", "file descriptor out of range");
  fd_set rs, ws, es;
  FD_ZERO(&rs); FD_ZERO(&ws); FD_ZERO(&es);
  FD_SET(fd, &es);
  int n = sp_io_select_timed(fd + 1, &rs, &ws, &es, timeout, until);
  if (n < 0 && errno == EINTR) { *intr = 1; return NULL; }
  if (n < 0) sp_raise_cls("IOError", "select failed");
  return n > 0 ? f : NULL;
}
sp_File *sp_io_wait_events(sp_File *f, double timeout, sp_int kind) {SP_GC_ROOT(f);
  for (;;) {
    int intr = 0;
    double until;
    sp_File *r = sp_io_wait_events_pass(f, timeout, kind, &intr, &until);
    if (!intr) return r;
    timeout = sp_io_trap_left(timeout, until);
  }
}
static int sp_io_wait_mask_once(int fd, int events, double timeout, double *until, int *intr) {
  *intr = 0;
#ifdef __APPLE__
  /* select(2) is used for IO::PRIORITY on macOS because poll(2) sets POLLPRI
     for ordinary readable pipe bytes. For fd >= FD_SETSIZE, allocate dynamic
     bitmasks (enabled by _DARWIN_UNLIMITED_SELECT). */
  if (events & 2) {
    if (fd < 0) sp_raise_cls("IOError", "select failed");
    if (fd < FD_SETSIZE) {
      fd_set rs, ws, es;
      FD_ZERO(&rs); FD_ZERO(&ws); FD_ZERO(&es);
      if (events & 1) FD_SET(fd, &rs);
      if (events & 4) FD_SET(fd, &ws);
      FD_SET(fd, &es);
      int n = sp_io_select_timed(fd + 1, &rs, &ws, &es, timeout, until);
      if (n < 0 && errno == EINTR) { *intr = 1; return -1; }
      if (n < 0) sp_raise_cls("IOError", "select failed");
      if (n == 0) return -1;
      return (FD_ISSET(fd, &rs) ? 1 : 0) | (FD_ISSET(fd, &es) ? 2 : 0) | (FD_ISSET(fd, &ws) ? 4 : 0);
    }
    size_t nwords = ((size_t)fd / 32u) + 1u;
    int32_t *buf = (int32_t *)calloc(3u * nwords, sizeof(int32_t));
    if (!buf) sp_raise_cls("NoMemoryError", "failed to allocate select set");
    int32_t *rs = (events & 1) ? buf : NULL;
    int32_t *ws = (events & 4) ? (buf + nwords) : NULL;
    int32_t *es = buf + 2u * nwords;
    size_t word = (size_t)fd / 32u;
    int32_t bit = (int32_t)((uint32_t)1u << ((unsigned)fd & 31u));
    double deadline = timeout > 0.0 ? sp_io_now() + timeout : 0.0;
    int n, saved_errno = 0;
    for (;;) {
      if (rs) rs[word] = bit;
      if (ws) ws[word] = bit;
      es[word] = bit;
      int capped = 0;
      struct timeval tv, *tvp;
      double t = timeout < 0.0 ? -1.0 : timeout == 0.0 ? 0.0 : sp_io_left(deadline, &capped);
      sp_io_sel_timeout(t, &tv, &tvp);
      n = SP_SIG_BLOCKING(select(fd + 1, (fd_set *)rs, (fd_set *)ws, (fd_set *)es, tvp));
      saved_errno = errno;
      if (n == 0 && capped) continue;
      *until = deadline;
      break;
    }
    int m = n > 0 ? (((rs && (rs[word] & bit)) ? 1 : 0) | ((es[word] & bit) ? 2 : 0) |
                     ((ws && (ws[word] & bit)) ? 4 : 0))
                  : -1;
    free(buf);
    if (n < 0 && saved_errno == EINTR) { *intr = 1; return -1; }
    if (n < 0) sp_raise_cls("IOError", "select failed");
    return m;
  }
#endif
  struct pollfd pf;
  pf.fd = fd; pf.revents = 0;
  pf.events = (short)((events & 1 ? POLLIN : 0) | (events & 2 ? POLLPRI : 0) | (events & 4 ? POLLOUT : 0));
  int n = sp_io_poll_timed(&pf, 1, timeout, until);
#ifdef __APPLE__
  /* a write to a pipe or a socket whose other end is closed does not block,
     and poll(2) returns POLLHUP alone; CRuby uses select(2) here, which marks
     the descriptor writable for the requested read/write bits. */
  if (n > 0 && (pf.revents & POLLHUP)) return ((events & 5) | (pf.revents & POLLPRI ? 2 : 0));
#endif
  if (n > 0)
    return (pf.revents & (POLLIN | POLLHUP | POLLERR) ? 1 : 0) | (pf.revents & POLLPRI ? 2 : 0) |
           (pf.revents & (POLLOUT | POLLERR) ? 4 : 0);
  if (n < 0 && errno == EINTR) { *intr = 1; return -1; }
  if (n < 0) sp_raise_cls("IOError", "select failed");
  return -1;
}
/* IO#wait's readiness: returns the bitmask of IO::READABLE (1), PRIORITY (2)
   and WRITABLE (4) once one of `events`, an error or a hang-up is ready, or
   -1 at the timeout. Masks covered by sp_io_wait_events wait there first;
   masks with IO::PRIORITY (or outside read/write) sleep in the scheduler
   (park) in 10ms slices under SP_THREADS so other green threads can run. */
int sp_io_wait_mask(sp_File *f, double timeout, int events) {SP_GC_ROOT(f);
  int rw = events & 5;
  int kind = !(events & 2) ? (rw == 1 ? 0 : rw == 4 ? 1 : rw == 5 ? 3 : -1) : -1;
  double end = sp_io_now() + timeout, left = timeout;
  for (;;) {
    int waited = kind >= 0 && left != 0.0;
    if (waited && !sp_io_wait_events(f, left, kind)) return -1;
    SP_IO_OPEN(f);
    int fd = sp_io_readiness_fd(f, NULL);
    double until;
    int intr = 0;
#ifdef SP_THREADS
    if (kind < 0 && left != 0.0) {
      int m = sp_io_wait_mask_once(fd, events, 0.0, &until, &intr);
      if (m >= 0) return m;
      if (intr) {
        sp_sig_after_wait();
        if (timeout >= 0.0) { left = end - sp_io_now(); if (left < 0.0) left = 0.0; }
        continue;
      }
      double slice = (left < 0.0 || left > 0.01) ? 0.01 : left;
      short park_ev = (short)((events & 1 ? POLLIN : 0) | (events & 4 ? POLLOUT : 0));
      if (park_ev) {
        extern int sp_sched_wait_io_timeout_unless(int, short, double, const unsigned char *);
        (void)sp_sched_wait_io_timeout_unless(fd, park_ev, slice, &f->closed);
      } else {
        sp_sched_sleep(slice);
      }
      if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
        sp_raise_cls("IOError", "stream closed in another thread");
      if (timeout >= 0.0) {
        left = end - sp_io_now();
        if (left <= 0.0) {
          SP_IO_OPEN(f);
          fd = sp_io_readiness_fd(f, NULL);
          int last = sp_io_wait_mask_once(fd, events, 0.0, &until, &intr);
          if (last >= 0) return last;
          if (intr) sp_sig_after_wait();
          return -1;
        }
      }
      continue;
    }
#endif
    int m = sp_io_wait_mask_once(fd, events, waited ? 0.0 : left, &until, &intr);
    if (m >= 0) return m;
    if (!intr && !waited) return -1;
    if (intr) sp_sig_after_wait();
    if (timeout >= 0.0) { left = end - sp_io_now(); if (left < 0.0) left = 0.0; }
  }
}

/* IO.select(read, write, error, timeout) -> [ready_read, ready_write,
   ready_error], or nil when the timeout expires first. A nil array stands for
   "watch nothing", so all three nil is just a sleep. */
sp_File *(*sp_user_to_io_hook)(sp_RbVal) = NULL;
sp_bool (*sp_user_write_hook)(sp_RbVal, int, sp_RbVal *) = NULL;
sp_bool (*sp_native_write_through)(sp_int) = NULL;
static sp_File *sp_select_io_of(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p) return (sp_File *)v.v.p;
  /* A user object that answers #to_io names the handle to wait on -- CRuby
     waits on wrappers this way, and a TLS socket is one. */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_user_to_io_hook) {
    sp_File *f = sp_user_to_io_hook(v);
    if (f) return f;
  }
  /* CRuby names nil, true and false by themselves, anything else by its class */
  const char *kind = v.tag == SP_TAG_NIL ? "nil"
                   : v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false")
                   : sp_poly_class_name(v);
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into IO", kind));
  return NULL;
}
/* A read-set IO stdio has already buffered input for is readable whatever
   its descriptor says: a #gets took the next line with the one it returned,
   and the descriptor can be empty. CRuby answers such an IO at once, beside
   whatever else is ready right now (rb_io_read_pending). */
static int sp_select_pending(sp_RbVal v) {
  sp_File *f = sp_select_io_of(v);
  if (!f || !f->fp || f->closed || !sp_io_hold(f)) return 0;
  int held = sp_io_pending(f) > 0;
  sp_io_release(f);
  return held;
}
/* The descriptor to wait on: the wait itself holds no use, and a close ends it. */
static int sp_select_fd(sp_File *f) {
  int fd = sp_io_fd_use(f);
  sp_io_fd_unuse(f);
  return fd;
}
/* One wait of sp_io_select, as sp_io_wait_events_pass. */
static sp_RbVal sp_io_select_pass(sp_PolyArray *rd, sp_PolyArray *wr, sp_PolyArray *er, double timeout, int *intr, double *until_out) {
  sp_PolyArray *src[3] = { rd, wr, er };
  sp_int pending = 0;
  for (sp_int i = 0; rd && i < rd->len; i++) pending += sp_select_pending(rd->data[i]);
  if (pending) timeout = 0.0;
  /* No PRIORITY set: this is a poll, and then no descriptor is out of range.
     select(2) cannot name one at or past FD_SETSIZE, and a server holding two
     descriptors per connection crosses that at a few hundred connections
     (#4314). An error set keeps select below, because poll's POLLPRI is not
     the same thing -- it reports readiness on macOS where select does not. */
  if (!er || er->len == 0) {
    sp_int nrd = rd ? rd->len : 0, nwr = wr ? wr->len : 0;
    sp_int nfd = nrd + nwr;
#ifdef SP_THREADS
    /* One IO and a real timeout still parks instead of polling: a poll here
       would hold the OS worker for the whole timeout (see sp_io_wait_events). */
    if (nfd == 1 && timeout != 0.0) {
      extern int sp_sched_wait_io_timeout(int fd, short events, double timeout_s);
      int g1 = nrd ? 0 : 1;
      sp_RbVal io1 = src[g1]->data[0];
      sp_File *f1 = sp_select_io_of(io1);
      if (!sp_sched_wait_io_timeout(sp_select_fd(f1), g1 == 0 ? POLLIN : POLLOUT, timeout))
        return sp_box_nil();
      sp_PolyArray *one1 = sp_PolyArray_new();
      SP_GC_ROOT(one1);
      for (int k = 0; k < 3; k++) {
        sp_PolyArray *part = sp_PolyArray_new();
        if (k == g1) sp_PolyArray_push(part, io1);
        sp_PolyArray_push(one1, sp_box_poly_array(part));
      }
      return sp_box_poly_array(one1);
    }
#endif
    struct pollfd spfs[64];
    void *pfs_gc = NULL;
    SP_GC_ROOT(pfs_gc);
    struct pollfd *pfs = spfs;
    if (nfd > 64) {
      pfs_gc = sp_gc_alloc((size_t)nfd * sizeof(struct pollfd), NULL, NULL);
      if (!pfs_gc) sp_raise_cls("NoMemoryError", "failed to allocate poll set");
      pfs = (struct pollfd *)pfs_gc;
    }
    int has_dup[2] = { 0, 0 };
    int max_grp_fd[2] = { -1, -1 };
    sp_int k = 0;
    for (int g = 0; g < 2; g++) {
      sp_int n = src[g] ? src[g]->len : 0;
      uint64_t seen[64];
      int track_dup = (n > 1);
      if (track_dup) memset(seen, 0, sizeof(seen));
      for (sp_int i = 0; i < n; i++) {
        sp_File *f = sp_select_io_of(src[g]->data[i]);
        int fd = sp_select_fd(f);
        pfs[k].fd = fd;
        pfs[k].events = (short)(g == 0 ? POLLIN : POLLOUT);
        pfs[k].revents = 0;
        k++;
        if (track_dup) {
          if (fd >= 0 && fd < 4096) {
            uint64_t bit = (uint64_t)1u << (fd & 63);
            if (seen[fd >> 6] & bit) has_dup[g] = 1;
            else seen[fd >> 6] |= bit;
            if (fd > max_grp_fd[g]) max_grp_fd[g] = fd;
          } else {
            has_dup[g] = 1;
            if (fd > max_grp_fd[g]) max_grp_fd[g] = fd;
          }
        }
      }
    }
    int pn;
#ifdef SP_THREADS
    /* Several handles park the same way one does: the thread waits through
       the scheduler for any of them and its OS worker runs other threads
       meanwhile. A poll here sat in the kernel on the worker, which capped a
       server's connections at SPINEL_WORKERS and, since a worker in a syscall
       never reaches a safepoint, held up every collection for as long as the
       wait lasted -- forever, on two quiet sockets (#4528). First try a
       zero-timeout poll so already-ready sets avoid parking altogether. */
    if (nfd > 1 && timeout != 0.0) {
      extern int sp_sched_wait_io_set(struct pollfd *set, int n, double timeout_s);
      do { pn = SP_SIG_BLOCKING(poll(pfs, (nfds_t)nfd, 0)); } while (pn < 0 && errno == EINTR);
      if (pn == 0) {
        double until = timeout < 0.0 ? 0.0 : sp_io_now() + timeout;
        for (;;) {
          double left = timeout < 0.0 ? -1.0 : until - sp_io_now();
          if (timeout >= 0.0 && left < 0.0) left = 0.0;
          if (!sp_sched_wait_io_set(pfs, (int)nfd, left)) { pn = 0; break; }
          do { pn = SP_SIG_BLOCKING(poll(pfs, (nfds_t)nfd, 0)); } while (pn < 0 && errno == EINTR);
          if (pn != 0) break;   /* ready (or an error to report): read back below */
          if (timeout >= 0.0 && sp_io_now() >= until) break;   /* woken at the deadline */
        }
      }
      if (pn < 0) sp_raise_cls("IOError", "select failed");
    }
    else
#endif
    {
      pn = sp_io_poll_timed(pfs, (nfds_t)nfd, timeout, until_out);
      if (pn < 0) {
        int eintr = errno == EINTR;
        if (!eintr) sp_raise_cls("IOError", "select failed");
        *intr = 1;
        return sp_box_nil();
      }
    }
    if (pn == 0 && !pending) return sp_box_nil();
    /* Read back per group (POLLIN vs POLLOUT): one IO can appear twice in a
       group (e.g. a #to_io wrapper beside the IO itself), and macOS sets
       revents on only one entry. Track duplicates per group so a POLLOUT on fd
       in wr never marks fd ready in rd, while keeping the common unique-fd
       case strictly O(N) with zero allocation. */
    sp_PolyArray *out2 = sp_PolyArray_new();
    SP_GC_ROOT(out2);
    sp_int base = 0;
    for (int g = 0; g < 3; g++) {
      sp_PolyArray *part = sp_PolyArray_new();
      sp_PolyArray_push(out2, sp_box_poly_array(part));
      sp_int n = (g < 2 && src[g]) ? src[g]->len : 0;
      if (g < 2 && has_dup[g] && n > 1) {
        if (max_grp_fd[g] < 4096) {
          uint64_t ready_bits[64];
          memset(ready_bits, 0, sizeof(ready_bits));
          for (sp_int i = 0; i < n; i++) {
            if (pfs[base + i].revents) {
              int fd = pfs[base + i].fd;
              if (fd >= 0 && fd < 4096) ready_bits[fd >> 6] |= (uint64_t)1u << (fd & 63);
            }
          }
          for (sp_int i = 0; i < n; i++) {
            int fd = pfs[base + i].fd;
            int ready = pfs[base + i].revents != 0 ||
                        (fd >= 0 && fd < 4096 && (ready_bits[fd >> 6] & ((uint64_t)1u << (fd & 63)))) ||
                        (g == 0 && pending && sp_select_pending(src[g]->data[i]));
            if (ready) sp_PolyArray_push(part, src[g]->data[i]);
          }
        } else {
          for (sp_int i = 0; i < n; i++) {
            int ready = pfs[base + i].revents != 0 || (g == 0 && pending && sp_select_pending(src[g]->data[i]));
            if (!ready) {
              int fd = pfs[base + i].fd;
              for (sp_int j = 0; j < n; j++) {
                if (pfs[base + j].revents && pfs[base + j].fd == fd) { ready = 1; break; }
              }
            }
            if (ready) sp_PolyArray_push(part, src[g]->data[i]);
          }
        }
      } else {
        for (sp_int i = 0; i < n; i++) {
          int ready = pfs[base + i].revents != 0 || (g == 0 && pending && sp_select_pending(src[g]->data[i]));
          if (ready) sp_PolyArray_push(part, src[g]->data[i]);
        }
      }
      base += n;
    }
    return sp_box_poly_array(out2);
  }
  fd_set sets[3];
  int maxfd = -1;
  for (int g = 0; g < 3; g++) {
    FD_ZERO(&sets[g]);
    sp_int n = src[g] ? src[g]->len : 0;
    for (sp_int i = 0; i < n; i++) {
      sp_File *f = sp_select_io_of(src[g]->data[i]);
      int fd = sp_select_fd(f);
      if (fd >= FD_SETSIZE) sp_raise_cls("IOError", "file descriptor out of range");
      FD_SET(fd, &sets[g]);
      if (fd > maxfd) maxfd = fd;
    }
  }
#ifdef SP_THREADS
  {
    sp_int nrd = rd ? rd->len : 0, nwr = wr ? wr->len : 0, ner = er ? er->len : 0;
    if (nrd + nwr == 1 && ner == 0 && timeout != 0.0) {
      extern int sp_sched_wait_io_timeout(int fd, short events, double timeout_s);
      int g = nrd ? 0 : 1;
      sp_RbVal io = src[g]->data[0];
      sp_File *f = sp_select_io_of(io);
      if (!sp_sched_wait_io_timeout(sp_select_fd(f), g == 0 ? POLLIN : POLLOUT, timeout)) return sp_box_nil();
      sp_PolyArray *one = sp_PolyArray_new();
      SP_GC_ROOT(one);
      for (int k = 0; k < 3; k++) {
        sp_PolyArray *part = sp_PolyArray_new();
        if (k == g) sp_PolyArray_push(part, io);
        sp_PolyArray_push(one, sp_box_poly_array(part));
      }
      return sp_box_poly_array(one);
    }
  }
#endif
  int n = sp_io_select_timed(maxfd + 1, &sets[0], &sets[1], &sets[2], timeout, until_out);
  if (n < 0 && errno == EINTR) { *intr = 1; return sp_box_nil(); }
  if (n < 0) sp_raise_cls("IOError", "select failed");
  if (n == 0 && !pending) return sp_box_nil();
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  for (int g = 0; g < 3; g++) {
    sp_PolyArray *part = sp_PolyArray_new();
    sp_int cnt = src[g] ? src[g]->len : 0;
    for (sp_int i = 0; i < cnt; i++) {
      sp_File *f = sp_select_io_of(src[g]->data[i]);
      FILE *fp = f && f->fp ? sp_io_hold(f) : NULL;
      if (!fp) continue;   /* closed during the wait */
      int fd = fileno(fp);
      sp_io_release(f);
      if ((FD_ISSET(fd, &sets[g]) || (g == 0 && pending && sp_select_pending(src[g]->data[i]))))
        sp_PolyArray_push(part, src[g]->data[i]);
    }
    sp_PolyArray_push(out, sp_box_poly_array(part));
  }
  return sp_box_poly_array(out);
}
sp_RbVal sp_io_select(sp_PolyArray *rd, sp_PolyArray *wr, sp_PolyArray *er, double timeout) {SP_GC_ROOT(rd);SP_GC_ROOT(wr);SP_GC_ROOT(er);
  for (;;) {
    int intr = 0;
    double until;
    sp_RbVal r = sp_io_select_pass(rd, wr, er, timeout, &intr, &until);
    if (!intr) return r;
    timeout = sp_io_trap_left(timeout, until);
  }
}

sp_int sp_io_sysopen(const char *path, sp_int flags, sp_int perm) {SP_GC_ROOT_STR(path);
  /* flags are CRuby's File::Constants (O_* on this platform); 0 is O_RDONLY.
     They were dropped at codegen and every sysopen was O_RDONLY -- a FIFO
     opened for writing hung waiting for a writer of its own (#4206). */
  int fd = open(path ? path : "", (int)flags, (mode_t)perm);
  if (fd < 0) {
    sp_file_raise_errno("rb_sysopen", path ? path : "");
  }
  return (sp_int)fd;
}

/* ---- Kernel#sleep -- relocated from spinel_rt.h. 0 optcarrot uses;
   sp_sched_sleep already lib-visible (sp_sched.h, included transitively
   via sp_io.h/sp_time.h -> check explicitly below). ---- */
#include "sp_sched.h"

/* Kernel#sleep with sub-second precision. Argument is seconds as a
   double so `sleep(0.5)` actually waits 500ms; the legacy `sleep((unsigned)0.5)`
   cast truncated to 0 and returned immediately. POSIX uses
   nanosleep(); Windows uses Sleep() (milliseconds). A negative input, NaN
   and one past CRuby's time range raise as rb_time_interval does. A zero
   one gives the other threads a turn, as CRuby's does:
   it returned at once, and threads that meet by `sleep 0` ran one after
   another on one worker. */
void sp_sleep(sp_float s) {
  if (isnan(s)) sp_raise_cls("RangeError", "NaN out of Time range");
  if (s < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
  if (isinf(s)) sp_raise_cls("RangeError", "Inf out of Time range");
  if ((double)s >= 9223372036854775808.0) sp_raise_cls("RangeError", sp_sprintf("%f out of Time range", (double)s));
  if (!(s > 0.0)) {
#ifdef SP_THREADS
    if (s == 0.0) {
      extern void sp_Thread_pass(void);   /* lib/sp_sched.c */
      sp_Thread_pass();
      sp_fiber_fire_inject_if_pending();
    }
#endif
    return;
  }
#ifdef SP_THREADS
  /* Scheduler-aware: park the green thread and free its OS worker for others; a
     monitor thread wakes it after the duration (see lib/sp_sched.c). */
  sp_sched_sleep((double)s);
#else
  /* a trap delivered meanwhile runs, and the sleep goes on, as CRuby's does */
  extern void sp_sleep_plain(double seconds, int raise_in_sleep, void (*on_eintr)(void));   /* lib/sp_sched.c */
  sp_sig_after_wait();   /* (one recorded since the last safe point does not wait for the sleep's end) */
  sp_sleep_plain((double)s, 1, sp_sig_after_wait);
#endif
}

/* A bare Kernel#sleep: until Thread#wakeup. With no threads nothing can
   wake it, so it sleeps for good, as CRuby's does. */
void sp_sleep_forever(void) {
#ifdef SP_THREADS
  sp_sched_sleep_forever();
#else
  for (;;) SP_SIG_BLOCKING(pause());
#endif
}

/* ---- BigRational box/scan/format ops -- relocated from spinel_rt.h.
   0 optcarrot uses. ---- */
#include "sp_str.h"   /* sp_str_concat for brat_to_s/inspect */

void sp_brat_scan(void *p) {
  sp_BigRational *r = (sp_BigRational *)p;
  if (r->num) sp_gc_mark(r->num);
  if (r->den) sp_gc_mark(r->den);
}
/* Construct a reduced big Rational: normalize the sign onto the numerator and
   divide out the gcd. den must be non-zero (callers pass a literal or a checked
   value). */
sp_RbVal sp_box_brat(sp_Bigint *num, sp_Bigint *den) {
  /* Five allocations run between reading these two and storing them in the
     object that will finally hold them -- the sign flip, the gcd, the two
     divisions and the BigRational itself -- and until that last store nothing
     but these locals refers to them. Rooting the SLOTS covers the
     reassignments too, since the root is the address. Unrooted, a big
     Rational read back as (0/0) and the arithmetic died inside the mark
     walker under SPINEL_GC_STRESS=1. */
  SP_GC_ROOT(num); SP_GC_ROOT(den);
  if (sp_bigint_sign(den) < 0) { num = sp_bigint_sub(sp_bigint_new_int(0), num); den = sp_bigint_sub(sp_bigint_new_int(0), den); }
  sp_Bigint *g = sp_bigint_gcd(num, den);
  SP_GC_ROOT(g);
  if (sp_bigint_sign(g) != 0) { num = sp_bigint_div(num, g); den = sp_bigint_div(den, g); }
  sp_BigRational *p = (sp_BigRational *)sp_gc_alloc(sizeof(sp_BigRational), NULL, sp_brat_scan);
  p->num = num; p->den = den;
  return sp_box_obj(p, SP_BUILTIN_BIG_RATIONAL);
}
/* ...and, for --int-overflow=promote, a value whose reduced terms fit sp_int
   as the small Rational, which compares equal to the same value made small
   (`(a * b) / (a * b)` is (1/1) the way Rational(1, 1) is): a Rational goes
   on as a big one only while it has to */
sp_RbVal sp_box_brat_norm(sp_Bigint *num, sp_Bigint *den) {
  sp_RbVal v = sp_box_brat(num, den);
  sp_BigRational *p = (sp_BigRational *)v.v.p;
  if (sp_bigint_bit_length(p->num) <= (intptr_t)(sizeof(sp_int) * 8 - 1) &&
      sp_bigint_bit_length(p->den) <= (intptr_t)(sizeof(sp_int) * 8 - 1))
    return sp_box_rational(sp_rational_new((sp_int)sp_bigint_to_int(p->num), (sp_int)sp_bigint_to_int(p->den)));
  return v;
}
/* Rational#to_i / #floor / #ceil / #round on a Bignum-numerator Rational.
   Every one of these used to go through sp_brat_to_f and a cast to sp_int:
   past the machine word the cast saturates, and a negative value lands on
   INTPTR_MIN -- which IS the nil sentinel, so Rational(-(2**70), 3).to_i
   answered nil rather than a number. The quotient is exact in bigint.
   sp_box_brat keeps the denominator positive, so the sign is the
   numerator's, and both operands below are non-negative where that matters
   (sp_bigint_div floors, which is only the same as truncating then). */
sp_Bigint *sp_brat_trunc_b(sp_BigRational *r) {        /* toward zero */
  sp_Bigint *n = r->num; SP_GC_ROOT(n);
  sp_Bigint *d = r->den; SP_GC_ROOT(d);
  sp_Bigint *z = sp_bigint_new_int(0); SP_GC_ROOT(z);
  int neg = sp_bigint_sign(n) < 0;
  sp_Bigint *a = n; SP_GC_ROOT(a);
  if (neg) a = sp_bigint_sub(z, n);
  sp_Bigint *q = sp_bigint_div(a, d); SP_GC_ROOT(q);
  return neg ? sp_bigint_sub(z, q) : q;
}
sp_Bigint *sp_brat_floor_b(sp_BigRational *r) {        /* toward -infinity */
  return sp_bigint_div(r->num, r->den);                /* mpz_mdiv already floors */
}
sp_Bigint *sp_brat_ceil_b(sp_BigRational *r) {         /* toward +infinity */
  sp_Bigint *d = r->den; SP_GC_ROOT(d);
  sp_Bigint *z = sp_bigint_new_int(0); SP_GC_ROOT(z);
  sp_Bigint *n = sp_bigint_sub(z, r->num); SP_GC_ROOT(n);
  sp_Bigint *q = sp_bigint_div(n, d); SP_GC_ROOT(q);
  return sp_bigint_sub(z, q);
}
sp_Bigint *sp_brat_round_b(sp_BigRational *r) {        /* nearest, half away from zero */
  sp_Bigint *n = r->num; SP_GC_ROOT(n);
  sp_Bigint *d = r->den; SP_GC_ROOT(d);
  sp_Bigint *z = sp_bigint_new_int(0); SP_GC_ROOT(z);
  sp_Bigint *one = sp_bigint_new_int(1); SP_GC_ROOT(one);
  int neg = sp_bigint_sign(n) < 0;
  sp_Bigint *a = n; SP_GC_ROOT(a);
  if (neg) a = sp_bigint_sub(z, n);
  sp_Bigint *q = sp_bigint_div(a, d); SP_GC_ROOT(q);
  sp_Bigint *qd = sp_bigint_mul(q, d); SP_GC_ROOT(qd);
  sp_Bigint *rem = sp_bigint_sub(a, qd); SP_GC_ROOT(rem);
  sp_Bigint *dbl = sp_bigint_add(rem, rem); SP_GC_ROOT(dbl);
  if (sp_bigint_cmp(dbl, d) >= 0) q = sp_bigint_add(q, one);
  return neg ? sp_bigint_sub(z, q) : q;
}

/* Lift a bignum (or an int) to a big Rational num/1. */
sp_RbVal sp_brat_from_bigint(sp_Bigint *n) {SP_GC_ROOT(n);   /* the denominator below allocates */
  return sp_box_brat(n, sp_bigint_new_int(1));
}
void sp_addrinfo_scan(void *p) {
  sp_Addrinfo *a = (sp_Addrinfo *)p;
  if (a->ip) sp_mark_string((void *)a->ip);
  if (a->afname) sp_mark_string((void *)a->afname);
  if (a->canon) sp_mark_string((void *)a->canon);
  if (a->raw) sp_mark_string((void *)a->raw);
  if (a->canonname) sp_mark_string((void *)a->canonname);
}
sp_RbVal sp_box_addrinfo(sp_Addrinfo *v) { return sp_box_obj(v, SP_BUILTIN_ADDRINFO); }
sp_RbVal sp_box_sockopt(sp_SockOpt *v) { return sp_box_obj(v, SP_BUILTIN_SOCKOPT); }
static void sp_sockopt_scan(void *p) {
  sp_SockOpt *o = (sp_SockOpt *)p;
  if (o->data) sp_mark_string((void *)o->data);
}
sp_SockOpt *sp_sockopt_new(sp_int family, sp_int level, sp_int optname, const char *data) {SP_GC_ROOT_STR(data);
  sp_SockOpt *o = (sp_SockOpt *)sp_gc_alloc(sizeof(sp_SockOpt), NULL, sp_sockopt_scan);
  o->family = family; o->level = level; o->optname = optname; o->data = NULL;
  SP_GC_ROOT(o);
  char *d = (char *)sp_str_from_bytes(data ? data : "", data ? (size_t)sp_str_byte_len(data) : 0);
  sp_str_mark_binary(d);
  sp_gc_wb((void *)o); o->data = sp_str_retained(d);
  return o;
}
/* Addrinfo.tcp / .udp / .ip / .unix, and the endpoint behind #local_address /
   #remote_address. `stype` is SOCK_STREAM / SOCK_DGRAM, 0 for a bare address. */
sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix) {SP_GC_ROOT_STR(ip);
  sp_Addrinfo *a = (sp_Addrinfo *)sp_gc_alloc(sizeof(sp_Addrinfo), NULL, sp_addrinfo_scan);
  a->ip = NULL; a->afname = NULL; a->canon = NULL; a->raw = NULL; a->canonname = NULL;
  SP_GC_ROOT(a);
  /* each sprintf can collect and promote the rooted object, so each store
     takes the barrier after the allocation it stores: one barrier after
     both was cleared by the second's collection, which freed the first */
  const char *s = sp_sprintf("%s", ip ? ip : "");
  sp_gc_wb((void *)a); a->ip = sp_str_retained(s);
  int v6 = !is_unix && ip && strchr(ip, ':') != NULL;
  s = sp_sprintf("%s", is_unix ? "AF_UNIX" : v6 ? "AF_INET6" : "AF_INET");
  sp_gc_wb((void *)a); a->afname = sp_str_retained(s);
  a->afamily = is_unix ? AF_UNIX : v6 ? AF_INET6 : AF_INET;
  a->pfamily = a->afamily;
  a->port = port;
  a->socktype = stype;
  a->protocol = 0;
  return a;
}
/* The sender a recvfrom(2) reports none for (a connected stream, an
   unbound UNIX peer): CRuby's Addrinfo of an empty sockaddr, whose family
   is AF_UNSPEC and whose packed form is "" */
sp_Addrinfo *sp_addrinfo_empty(sp_int stype) {
  sp_Addrinfo *a = sp_addrinfo_new("", 0, stype, 0);
  SP_GC_ROOT(a);
  const char *s = sp_sprintf("%s", "AF_UNSPEC");
  sp_gc_wb((void *)a); a->afname = sp_str_retained(s);
  a->afamily = AF_UNSPEC;
  a->pfamily = AF_UNSPEC;
  return a;
}
/* Addrinfo#inspect_sockaddr, the address part of #inspect: ip:port
   ([ip]:port for IPv6, the address alone for port 0), and a UNIX path as
   CRuby shows it -- an absolute one as it is, another after "UNIX ", an
   empty one as the sockaddr it packs, and one with a byte that is not a
   printable ASCII graphic (an abstract name's NUL, a space) as hex bytes */
const char *sp_addrinfo_inspect_sockaddr(sp_Addrinfo *a) {SP_GC_ROOT(a);
  if (!a) return sp_sprintf("nil");
  if (a->afamily == AF_UNSPEC) return sp_sprintf("empty-sockaddr");
  if (a->raw) return sp_sprintf("%s", a->ip);
  if (strcmp(a->afname, "AF_UNIX") == 0) {
    const char *p = a->ip ? a->ip : "";
    size_t n = (size_t)sp_str_byte_len(p);
    if (n == 0) return sp_sprintf("empty-path-AF_UNIX-sockaddr");
    int graph = 1;
    for (size_t i = 0; i < n && graph; i++) graph = (unsigned char)p[i] > 0x20 && (unsigned char)p[i] < 0x7f;
    if (graph) return sp_sprintf(p[0] == '/' ? "%s" : "UNIX %s", p);
    char *hex = (char *)malloc(5 + n * 3 + 1);
    if (!hex) sp_raise_cls("NoMemoryError", "failed to allocate memory");
    size_t k = (size_t)snprintf(hex, 6, "UNIX");
    for (size_t i = 0; i < n; i++) k += (size_t)snprintf(hex + k, 4, ":%02x", (unsigned char)p[i]);
    const char *r = sp_sprintf("%s", hex);
    free(hex);
    return r;
  }
  if (a->port == 0) return sp_sprintf("%s", a->ip);
  if (strcmp(a->afname, "AF_INET6") == 0) return sp_sprintf("[%s]:%lld", a->ip, (long long)a->port);
  return sp_sprintf("%s:%lld", a->ip, (long long)a->port);
}
const char *sp_addrinfo_inspect(sp_Addrinfo *a) {SP_GC_ROOT(a);
  if (!a) return sp_sprintf("nil");
  const char *ust = a->socktype == SOCK_DGRAM ? " SOCK_DGRAM"
                  : a->socktype == SOCK_STREAM ? " SOCK_STREAM"
#ifdef SOCK_SEQPACKET
                  : a->socktype == SOCK_SEQPACKET ? " SOCK_SEQPACKET"
#endif
#ifdef SOCK_RAW
                  : a->socktype == SOCK_RAW ? " SOCK_RAW"
#endif
                  : "";
  const char *sa = sp_addrinfo_inspect_sockaddr(a);
  SP_GC_ROOT_STR(sa);
  if (a->afamily == AF_UNSPEC || a->raw || strcmp(a->afname, "AF_UNIX") == 0) return sp_sprintf("#<Addrinfo: %s%s>", sa, ust);
  const char *st = a->socktype == SOCK_DGRAM ? " UDP"
                 : a->socktype == SOCK_STREAM ? " TCP" : "";
  /* the host name it was resolved from follows in parentheses, as CRuby's */
  const char *cn = a->canon ? sp_sprintf(" (%s)", a->canon) : "";
  return sp_sprintf("#<Addrinfo: %s%s%s>", sa, st, cn);
}
const char *sp_brat_to_s(sp_BigRational *r) {SP_GC_ROOT(r);
  /* Each text is a fresh string-heap string that nothing but its local refers
     to across an allocation: the numerator's while the denominator's is
     converted, the denominator's while the inner concat builds "num/". A
     collection landing in either window swept that text, and the Rational
     read back as "/1" or "3/" on a plain build. sp_str_concat roots its own
     arguments, so these two locals are the only bare holds. */
  const char *ns = sp_bigint_to_s(r->num);
  SP_GC_ROOT_STR(ns);
  const char *ds = sp_bigint_to_s(r->den);
  SP_GC_ROOT_STR(ds);
  return sp_str_concat(sp_str_concat(ns, SPL("/")), ds);
}
const char *sp_brat_inspect(sp_BigRational *r) {SP_GC_ROOT(r);
  return sp_str_concat(sp_str_concat(SPL("("), sp_brat_to_s(r)), SPL(")"));
}
/* The nearest Float to num/den, as CRuby's Rational#to_f answers it: each
   term made a Float first and then divided rounded twice
   (Rational(1, 10**23).to_f read 1.0000000000000001e-23). The quotient is
   taken in Bignums with about 62 bits, a nonzero remainder kept in its low
   bit, and the one rounding is the conversion of that to a double. */
sp_Bigint *sp_bigint_pow(sp_Bigint *base, int64_t exp);
#if SP_USE_FLOAT32
sp_float sp_brat_to_f(sp_BigRational *r) { return (sp_float)sp_brat_to_d(r); }
#endif
double sp_brat_to_d(sp_BigRational *r) {SP_GC_ROOT(r);
  int sn = sp_bigint_sign(r->num), sd = sp_bigint_sign(r->den);
  if (sn == 0 || sd == 0) return sp_bigint_to_double(r->num) / sp_bigint_to_double(r->den);
  sp_Bigint *zero = sp_bigint_new_int(0); SP_GC_ROOT(zero);
  sp_Bigint *n = sn < 0 ? sp_bigint_sub(zero, r->num) : r->num; SP_GC_ROOT(n);
  sp_Bigint *d = sd < 0 ? sp_bigint_sub(zero, r->den) : r->den; SP_GC_ROOT(d);
  intptr_t s = 62 - (sp_bigint_bit_length(n) - sp_bigint_bit_length(d));
  sp_Bigint *two = sp_bigint_new_int(2); SP_GC_ROOT(two);
  sp_Bigint *sc = sp_bigint_pow(two, (int64_t)(s < 0 ? -s : s)); SP_GC_ROOT(sc);
  if (s > 0) n = sp_bigint_mul(n, sc); else if (s < 0) d = sp_bigint_mul(d, sc);
  SP_GC_ROOT(n); SP_GC_ROOT(d);
  sp_Bigint *q = sp_bigint_div(n, d); SP_GC_ROOT(q);
  sp_Bigint *qd = sp_bigint_mul(q, d); SP_GC_ROOT(qd);
  int64_t qi = sp_bigint_to_int(q);
  if (sp_bigint_cmp(qd, n) != 0) qi |= 1;
  double v = ldexp((double)qi, (int)-s);
  return (sn < 0) != (sd < 0) ? -v : v;
}

/* ---- Marshal.dump/load helpers -- relocated from spinel_rt.h. 0 optcarrot
   uses. ---- */

/* Marshal implementation moved to lib/sp_marshal.c. These small wrappers give
   the standalone serializer construction primitives that need spinel_rt.h
   types; sp_tu_init (codegen) installs them into sp_marshal_v along with the
   generated sym_intern / obj_dump / obj_load. */
sp_RbVal sp_marv_arr_new(void) { return sp_box_poly_array(sp_PolyArray_new()); }
void sp_marv_arr_push(sp_RbVal a, sp_RbVal v) {SP_GC_ROOT_RBVAL(a);SP_GC_ROOT_RBVAL(v); sp_PolyArray_push((sp_PolyArray *)a.v.p, v); }
/* a loaded Complex keeps each part's kind (fl), which its eql?, hash and inspect read */
sp_RbVal sp_marv_box_complex(sp_RbVal re, sp_RbVal im) {
  /* each part as its kind */
  sp_CplxPart p[2];
  unsigned fl = 0;
  sp_RbVal v[2] = { re, im };
  for (int k = 0; k < 2; k++) {
    p[k].r.num = 0; p[k].r.den = 0;
    if (v[k].tag == SP_TAG_FLT) { p[k].f = v[k].v.f; fl |= k ? SP_CPLX_IM_F : SP_CPLX_RE_F; }
    else if (v[k].tag == SP_TAG_OBJ && v[k].cls_id == SP_BUILTIN_RATIONAL && v[k].v.p) { p[k].r = *(sp_Rational *)v[k].v.p; fl |= k ? SP_CPLX_IM_R : SP_CPLX_RE_R; }
    else if (v[k].tag == SP_TAG_INT) p[k].i = v[k].v.i;
    else sp_raise_cls("RangeError", "Complex part out of sp_int range");
  }
  return sp_box_complex(sp_complex_parts(p[0], p[1], fl));
}
sp_RbVal sp_marv_box_rational(sp_int n, sp_int d) { return sp_box_rational(sp_rational_new(n, d)); }
void sp_marv_raise(const char *cls, const char *msg) {SP_GC_ROOT_STR(msg); sp_raise_cls(cls, msg); }

/* ---- Regexp gsub/sub-with-Hash + Signal/Interrupt exception ctors --
   relocated from spinel_rt.h. 0 optcarrot uses. ---- */
#include "sp_exc.h"

static inline int sp_bytes_non_ascii(const char *p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if ((unsigned char)p[i] >= 0x80) return 1;
  return 0;
}

static inline uint64_t sp_bytes_str_hash(const char *m, size_t mlen, int m_bin, int *saw_high) {
  int hi;
  uint64_t hk = sp_str_hash_n(m, mlen, &hi);
  if (hi && m_bin) hk ^= 0x9e3779b97f4a7c15ULL;
  if (!hk) hk = 1;
  *saw_high = hi;
  return hk;
}

static inline const char *re_gsub_str_hash_lookup(sp_StrStrHash *h, const char *m, size_t mlen, int m_bin) {
  if (!h) return &("\xff" "")[1];
  sp_strelem res = h->default_v;
  if (h->len > 0 && h->keys) {
    int hi = 0;
    uint64_t hk = sp_bytes_str_hash(m, mlen, m_bin, &hi);
    sp_int idx = (sp_int)(hk & (uint64_t)h->mask);
    while (h->keys[idx]) {
      const char *sk = h->keys[idx];
      if (sp_str_byte_len(sk) == mlen && (mlen == 0 || memcmp(sk, m, mlen) == 0)) {
        if (!hi || (sp_str_is_binary(sk) ? 1 : 0) == m_bin) {
          res = h->vals[idx];
          break;
        }
      }
      idx = (idx + 1) & h->mask;
    }
  }
  const char *s = SP_SEB(res);
  return s ? s : &("\xff" "")[1];
}

/* String#gsub(regex, hash) -- per-match hash lookup form. CRuby's
 * semantics: each matched substring is looked up as a key in the
 * hash; the value (if present) is the replacement, otherwise the
 * matched substring is dropped (CRuby returns "", not the match).
 * Used by html_escape / json_escape idioms (gsub(/[&<>]/, ESCAPES)). */
static const char *re_gsub_hash(mrb_regexp_pattern *pat, const char *str, sp_StrStrHash *h, sp_PolyPolyHash *ph) {SP_GC_ROOT_STR(str);SP_GC_ROOT(h);SP_GC_ROOT(ph);
  sp_re_check_subject(pat, str);
  /* (a nil pattern raises before the scratch below is taken: the raise
     would jump past its free) */
  if (!pat) sp_re_nil_pattern();
  int64_t slen = (int64_t)sp_str_byte_len(str);
  const int str_bin = sp_str_is_binary(str) ? 1 : 0;
  const int ascii = sp_str_ascii_name(str);
  /* malloc scratch (realloc-safe); exact-sized string emitted below. */
  /* a short subject (an attribute being escaped, the common call) builds on
     the stack: the malloc was one of the two a page render made per escape */
  char out_sb[512];
  size_t cap = (slen * 2) + 64; char *out = cap <= sizeof out_sb ? out_sb : (char *)malloc(cap); size_t olen = 0;
  int st = str_bin;   /* the encoding so far, by the rule of String#+ (sp_str_enc_step) */
  size_t enc_scanned = 0;
  int out_non_ascii = 0;
  int matched = 0;
  int64_t pos = 0;
  const int ncaps = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, ncaps);
  SP_RE_CAPS(lastcaps, ncaps);   /* the last match, for `$~` */
  int lastn = 0;
  #define GSH_GROW(need) do { size_t _nc = (need); \
    if (out == out_sb) { char *_o = (char *)malloc(_nc); memcpy(_o, out, olen); out = _o; } \
    else out = (char *)realloc(out, _nc); \
    cap = _nc; } while (0)
  #define GSH_ENC_STEP(part, plen, pbin) do { \
    int _pb = (pbin); size_t _pl = (plen); \
    if (SP_UNLIKELY(_pb != st && _pl > 0)) { \
      if (sp_bytes_non_ascii((part), _pl)) { \
        if (!out_non_ascii && enc_scanned < olen) { \
          out_non_ascii = sp_bytes_non_ascii(out + enc_scanned, olen - enc_scanned); \
          enc_scanned = olen; \
        } \
        if (out_non_ascii) { \
          if (out != out_sb) free(out); \
          sp_str_enc_incompatible(st); \
        } \
        st = _pb; \
        out_non_ascii = 1; \
        enc_scanned = olen + _pl; \
      } \
    } \
  } while (0)
  while (pos <= slen) {
    int n = sp_re_exec_ck(pat, str, slen, pos, caps, ncaps, str_bin);
    if (n <= 0 || caps[0] < 0) break;
    matched = 1;
    if (sp_re_track_last) { lastn = n > ncaps ? ncaps : n; memcpy(lastcaps, caps, sizeof(int) * (size_t)lastn); }
    size_t before = (size_t)(caps[0] - pos);
    size_t mlen = (size_t)(caps[1] - caps[0]);
    const char *rep = ph ? sp_PolyPolyHash_repl_bytes(ph, str + caps[0], mlen, str_bin)
                         : re_gsub_str_hash_lookup(h, str + caps[0], mlen, str_bin);
    if (!rep) rep = &("\xff" "")[1];
    size_t rlen = sp_str_byte_len(rep);
    if (olen + before + rlen >= cap) GSH_GROW(((olen + before + rlen) * 2) + 64);
    if (before > 0) {
      GSH_ENC_STEP(str + pos, before, str_bin);
      memcpy(out + olen, str + pos, before);
      olen += before;
    }
    if (rlen > 0) {
      GSH_ENC_STEP(rep, rlen, sp_str_is_binary(rep) ? 1 : 0);
      memcpy(out + olen, rep, rlen);
      olen += rlen;
    }
    if (caps[0] == caps[1]) {
      /* Zero-width match: keep the source char at this position and step
         past it (see sp_re_gsub for the rationale). */
      if (caps[1] < slen) {
        if (olen + 1 >= cap) GSH_GROW((olen * 2) + 64);
        GSH_ENC_STEP(str + caps[1], 1, str_bin);
        out[olen++] = str[caps[1]];
      }
      pos = caps[1] + 1;
    } else {
      pos = caps[1];
    }
  }
  if (!matched) {
    if (out != out_sb) free(out);
    if (sp_re_track_last) sp_re_set_last_match(pat, str, lastcaps, 0);
    char *res = sp_str_alloc((size_t)slen);
    if (slen > 0) memcpy(res, str, (size_t)slen);
    if (st == 1) sp_str_mark_binary(res);
    else if (ascii) sp_str_apply_encoding(res, SP_STR_US_ASCII);
    return res;
  }
  sp_re_sub_matched = 1;   /* (the bang forms' nil contract: a match, whatever it wrote) */
  if (pos < slen) {
    size_t rest = (size_t)(slen - pos);
    if (olen + rest >= cap) GSH_GROW(olen + rest + 1);
    GSH_ENC_STEP(str + pos, rest, str_bin);
    memcpy(out + olen, str + pos, rest);
    olen += rest;
  }
  #undef GSH_ENC_STEP
  #undef GSH_GROW
  if (sp_re_track_last) sp_re_set_last_match(pat, str, lastcaps, lastn);
  char *res = sp_str_alloc(olen);
  memcpy(res, out, olen);
  if (out != out_sb) free(out);
  if (st == 1) sp_str_mark_binary(res);   /* the receiver's encoding, or the one its replacements took it to */
  else if (ascii && !sp_bytes_non_ascii(res, olen)) sp_str_apply_encoding(res, SP_STR_US_ASCII);
  return res;
}
const char *sp_re_gsub_str_str_hash(mrb_regexp_pattern *pat, const char *str, sp_StrStrHash *h) {
  return re_gsub_hash(pat, str, h, NULL);
}
const char *sp_re_gsub_poly_hash(mrb_regexp_pattern *pat, const char *str, sp_PolyPolyHash *h) {
  return re_gsub_hash(pat, str, NULL, h);
}
/* Issue #910: sub(regex, hash) -- same lookup semantics as
   sp_re_gsub_str_str_hash but only the first match. */
static const char *re_sub_hash(mrb_regexp_pattern *pat, const char *str, sp_StrStrHash *h, sp_PolyPolyHash *ph) {SP_GC_ROOT(h);SP_GC_ROOT(ph);SP_GC_ROOT_STR(str);
  sp_re_check_subject(pat, str);
  int64_t slen = (int64_t)sp_str_byte_len(str);
  const int ncaps = sp_re_ncaps(pat);
  SP_RE_CAPS(caps, ncaps);
  int str_bin = sp_str_is_binary(str) ? 1 : 0;
  int n = sp_re_exec_ck(pat, str, slen, 0, caps, ncaps, str_bin);
  if (n <= 0 || caps[0] < 0) { if (sp_re_track_last) sp_re_clear_last_match(); return str; }
  sp_re_sub_matched = 1;
  size_t mlen = (size_t)(caps[1] - caps[0]);
  /* a missing key answers the hash's DEFAULT, which is what Hash.new("?")
     exists for; hard-coding "" dropped it (#3824) */
  const char *key = sp_sub_hash_key(str, NULL, (size_t)caps[0], mlen, 0);
  SP_GC_ROOT_STR(key);
  const char *rep;
  if (key) rep = ph ? sp_PolyPolyHash_repl(ph, key) : h ? sp_StrStrHash_get(h, key) : NULL;
  else rep = ph ? sp_PolyPolyHash_repl_bytes(ph, str + caps[0], mlen, str_bin)
                : re_gsub_str_hash_lookup(h, str + caps[0], mlen, str_bin);
  if (!rep) rep = &("\xff" "")[1];
  /* a value's to_s is a new String, held across the allocations below */
  SP_GC_ROOT_STR(rep);
  size_t rlen = sp_str_byte_len(rep);
  size_t rest = (size_t)(slen - caps[1]);
  size_t total = (size_t)caps[0] + rlen + rest;
  if (sp_re_track_last) sp_re_set_last_match(pat, str, caps, n);
  char *out = sp_str_alloc_raw(total + 1);
  memcpy(out, str, (size_t)caps[0]);
  memcpy(out + caps[0], rep, rlen);
  memcpy(out + caps[0] + rlen, str + caps[1], rest);
  out[total] = 0;
  sp_str_set_len(out, total);
  return sp_str_bin_cat_like(str, rep, out);   /* as the receiver + the replacement, as sp_re_sub's */
}
const char *sp_re_sub_str_str_hash(mrb_regexp_pattern *pat, const char *str, sp_StrStrHash *h) {
  return re_sub_hash(pat, str, h, NULL);
}
const char *sp_re_sub_poly_hash(mrb_regexp_pattern *pat, const char *str, sp_PolyPolyHash *h) {
  return re_sub_hash(pat, str, NULL, h);
}
/* msg: an explicit second argument overrides the SIG<name> message (only the
   Integer-signal form accepts one, matching CRuby); NULL keeps the default. */
sp_Exception *sp_signal_exc_new_m(sp_RbVal sig, const char *msg) {SP_GC_ROOT_RBVAL(sig);SP_GC_ROOT_STR(msg);
  /* (a number first, through to_int, a Float's too, where trap and Process.kill take none) */
  if (sig.tag == SP_TAG_FLT) sig = sp_box_int((sp_int)sig.v.f);
  else if (sig.tag == SP_TAG_OBJ && sig.cls_id >= 0 && sig.v.p && sp_obj_to_int_fn) {
    int ok = 0;
    sp_int n = sp_obj_to_int_fn((int)sig.cls_id, sig.v.p, &ok);
    if (ok) sig = sp_box_int(n);
  }
  if (msg && sig.tag != SP_TAG_INT)
    sp_raise_cls("ArgumentError", "wrong number of arguments");
  int no = sp_signal_resolve(sig);
  const char *nm = sp_signal_signame(no);
  sp_Exception *e = sp_exc_new("SignalException",
                               msg ? msg : sp_sprintf("SIG%s", nm ? nm : "?"));
  SP_GC_ROOT(e);
  e->xkey = sp_box_int((sp_int)no);
  return e;
}
sp_Exception *sp_signal_exc_new(sp_RbVal sig) {SP_GC_ROOT_RBVAL(sig);
  return sp_signal_exc_new_m(sig, NULL);
}
/* The signal of an exception nothing rescued, or 0 for one that is no
   signal's: a SignalException's or an Interrupt's number, kept beside it
   however it was made (sp_signal_exc_new_m, sp_exc_new), else the name its
   message carries, with or without SIG, or a number, for an object the
   program made another way. */
int sp_exc_signal_of(const char *cls, const char *msg, void *ending) {
  /* An Errno::EPIPE a write to STDOUT raised ends the program by SIGPIPE,
     as CRuby's does: its rb_sys_fail_on_write marks the exception a write
     to STDOUT raises with the signal, and rb_ec_cleanup re-raises it, so a
     program whose reader is gone (`prog | head`) ends as the reader's end
     ends any writer, with no report. The runtime's raise carries the class
     and the message, so the mark is the STDOUT handle's path in the message
     (sp_file_raise_errno): a re-raise keeps it, and a STDOUT reopened onto
     another handle writes under that handle's path, as CRuby's reopen
     drops the mark. */
  if (!strcmp(cls, "Errno::EPIPE")) {
    const char *t = msg && sp_cmsg_p(msg) ? msg + SP_CMSG_HDR : msg;
    const char *at = t ? strstr(t, " @ ") : NULL;
    return at && !strcmp(at + 3, "write - <STDOUT>") ? SIGPIPE : 0;
  }
  if (strcmp(cls, "SignalException") && strcmp(cls, "Interrupt")) return 0;
  sp_Exception *e = (sp_Exception *)ending;
  if (e && e->xkey.tag == SP_TAG_INT && sp_signal_signame(e->xkey.v.i)) return (int)e->xkey.v.i;
  if (!strcmp(cls, "Interrupt")) return SIGINT;
  if (!msg || !msg[0]) return 0;
  const char *nm = msg;
  if (!strncmp(nm, "SIG", 3)) nm += 3;
  for (int no = 1; no < NSIG; no++) {
    const char *s = sp_signal_signame(no);
    if (s && !strcmp(s, nm)) return no;
  }
  char *end;
  long no = strtol(msg, &end, 10);
  return end != msg && !*end && no > 0 && no < NSIG && sp_signal_signame((sp_int)no) ? (int)no : 0;
}
/* An exception nothing rescued that is a signal's: the process ends by that
   signal, as CRuby's does, so its parent reads 130 for an Interrupt and 143
   for a SIGTERM, whichever signal the exception names (it ended with status
   1 for any but SIGINT and SIGTERM). */
void sp_exc_resignal(int no) {
  if (!no) return;
  fflush(NULL);   /* the buffered output exit() would have written */
#ifndef SP_NO_SIGNALS
  signal(no, SIG_DFL);
#endif
  raise(no);
}
sp_Exception *sp_interrupt_new(const char *msg) {SP_GC_ROOT_STR(msg);
  sp_Exception *e = sp_exc_new("Interrupt", (msg && msg[0]) ? msg : "Interrupt");
  SP_GC_ROOT(e);
  e->xkey = sp_box_int((sp_int)SIGINT);
  return e;
}

/* ---- FFI array data / array-kind length / sp_Class unbox -- relocated
   from spinel_rt.h. 0 optcarrot uses. ---- */

/* FFI array hand-off from a POLY slot: dispatch on the RUNTIME storage kind.
   A poly value may hold any array variant -- an int array that poly-collapsed
   still boxes an sp_IntArray (cls_id INT_ARRAY), and reinterpreting its .v.p
   as sp_PolyArray* read garbage lengths and marshalled NULL (the toy LoRA
   flatline). nil passes as NULL (the C idiom for an absent array); any other
   runtime kind raises loudly rather than silently handing the callee NULL. */
const int64_t *sp_ffi_int_array_data(sp_RbVal v) { v = sp_arr_res(v);SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_INT_ARRAY)
    return sp_IntArray_ffi_data((sp_IntArray *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY)
    return sp_PolyArray_ffi_int_data((sp_PolyArray *)v.v.p);
  if (v.tag == SP_TAG_NIL) return (const int64_t *)0;
  sp_raise_cls("TypeError", "no implicit conversion into an FFI :int_array");
  return (const int64_t *)0;  /* unreached */
}
const double *sp_ffi_float_array_data(sp_RbVal v) { v = sp_arr_res(v);SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLT_ARRAY)
    return sp_FloatArray_ffi_data((sp_FloatArray *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY)
    return sp_PolyArray_ffi_float_data((sp_PolyArray *)v.v.p);
  if (v.tag == SP_TAG_NIL) return (const double *)0;
  sp_raise_cls("TypeError", "no implicit conversion into an FFI :float_array");
  return (const double *)0;  /* unreached */
}
/* FFI array hand-off. Concrete arrays expose their element storage zero-copy
   (sp_int/sp_float are int64/double on 64-bit targets, and
   converted into a fresh buffer where they are narrower: 32-bit sp_int, SP_USE_FLOAT32). A poly_array can't
   be punned -- its ->data is sp_RbVal[] (boxed) -- so unbox element-wise into
   a fresh GC-tracked buffer (sp_gc_alloc_nogc: no collection mid-build, so a
   sibling array arg's buffer can't be swept; freed at a later GC). */
const int64_t *sp_PolyArray_ffi_int_data(sp_PolyArray *a) {SP_GC_ROOT(a);
  if (!a || a->len <= 0) return (const int64_t *)0;
  int64_t *buf = (int64_t *)sp_gc_alloc_nogc((size_t)a->len * sizeof(int64_t), NULL, NULL);
  for (sp_int i = 0; i < a->len; i++) buf[i] = (int64_t)a->data[i].v.i;
  return buf;
}
const double *sp_PolyArray_ffi_float_data(sp_PolyArray *a) {SP_GC_ROOT(a);
  if (!a || a->len <= 0) return (const double *)0;
  double *buf = (double *)sp_gc_alloc_nogc((size_t)a->len * sizeof(double), NULL, NULL);
  for (sp_int i = 0; i < a->len; i++) buf[i] = (double)a->data[i].v.f;
  return buf;
}
/* Element count of an array-kind value, or -1 if `el` is not an array (a
   non-object, a user object, a hash, etc.). Lets assoc/rassoc skip non-array
   and too-short pairs without indexing them, so a `nil` search key cannot
   spuriously match an out-of-bounds (nil) read. */
sp_int sp_array_kind_len(sp_RbVal el) { el = sp_arr_res(el);
  if (el.tag != SP_TAG_OBJ || !el.v.p) return -1;
  switch (el.cls_id) {
    case SP_BUILTIN_INT_ARRAY:
    case SP_BUILTIN_SYM_ARRAY:  return ((sp_IntArray *)el.v.p)->len;
    case SP_BUILTIN_FLT_ARRAY:  return ((sp_FloatArray *)el.v.p)->len;
    case SP_BUILTIN_STR_ARRAY:  return ((sp_StrArray *)el.v.p)->len;
    case SP_BUILTIN_POLY_ARRAY: return ((sp_PolyArray *)el.v.p)->len;
    case SP_BUILTIN_PTR_ARRAY:  return ((sp_PtrArray *)el.v.p)->len;
    default: return -1;
  }
}
sp_Class sp_unbox_class(sp_RbVal v) {
  if (v.tag != SP_TAG_CLASS) return SP_CLASS_NIL;
  if (v.cls_id == SP_CLASS_BY_NAME) { sp_Class c = {-1, v.v.s}; return c; }
  { sp_Class c = {(sp_int)v.cls_id}; return c; }
}

/* The nil of a nullable slot on the RIGHT of an arithmetic operator: the
   coercion failure CRuby reports from Integer#+ / Float#+ (the left side's
   nil is NoMethodError, raised by sp_nil_recv through sp_oint_val). */
SP_NORETURN void sp_raise_nil_opnd(const char *cls) {SP_GC_ROOT_STR(cls);
  sp_raise_cls("TypeError", sp_sprintf("nil can't be coerced into %s", cls));
}

/* A comparison whose operand is nil: nil on the LEFT has no `<`, and nil on
   the right is the Comparable failure CRuby reports from Integer#< /
   Float#< (#4567). */
SP_NORETURN void sp_raise_nil_cmp(int left_nil, const char *op, const char *cls) {SP_GC_ROOT_STR(op);SP_GC_ROOT_STR(cls);
  if (left_nil)
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for nil", op));
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with nil failed", cls));
}

/* A comparison of two Floats where one is NaN: CRuby's Float#<=> answers
   nil, and the caller (min, max) reports the Float it compared with. */
SP_NORETURN void sp_raise_float_cmp(sp_float with) {
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of Float with %s failed", sp_float_to_s(with)));
}

/* A nil that reached a strict Integer argument slot through an `Integer?`
   variable. The literal `s[nil]` already raised this from the emitter; the
   slot's nil is the same nil, so it gets the same message (#4896). CRuby
   words it by the conversion the slot makes: 0 rb_num2long's, 1
   rb_convert_type's (and NUM2SIZET's), 2 NUM2OFFT's, an IO offset (rb_num2long's wording where off_t is a long, rb_num2ll's
   where it is wider: a 32-bit build, macOS). */
SP_NORETURN void sp_raise_nil_bitop(const char *op) {
  sp_raise_cls("TypeError", sp_sprintf("nil receiver of %s where the answer is used as an Integer (nil %s x is true or false)", op, op));
}
SP_NORETURN void sp_raise_nil_to_int(int of_wording) {
  sp_raise_cls("TypeError", of_wording == 2 ? (sizeof(off_t) == sizeof(long) ? "no implicit conversion from nil to integer"
                                                                              : "no implicit conversion from nil")
                            : of_wording ? "no implicit conversion of nil into Integer"
                                         : "no implicit conversion from nil to integer");
}

/* A nil that reached a strict Float argument slot */
SP_NORETURN void sp_raise_nil_to_float(void) {
  sp_raise_cls("TypeError", "can't convert nil into Float");
}

SP_NORETURN void sp_raise_nil_float_op(int left_nil, const char *op) {SP_GC_ROOT_STR(op);
  if (left_nil)
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for nil", op));
  sp_raise_cls("TypeError", "nil can't be coerced into Float");
}

/* `Queue#freeze` raises rather than freezing: a frozen queue could never be
   pushed to again, so Ruby refuses it outright. Names the receiver the way
   CRuby's message does, so a SizedQueue reports as one. */
SP_NORETURN void sp_raise_cannot_freeze(const char *cls, void *p) {
  sp_raise_cls("TypeError",
               sp_sprintf("cannot freeze #<%s:0x%016llx>", cls ? cls : "Object",
                          (unsigned long long)(uintptr_t)p));
}

/* ---- String#encode(dst [, src] [, invalid:, undef:, replace:]) ----
   The runtime models UTF-8 and ASCII-8BIT, and US-ASCII as UTF-8 that holds
   only ASCII (docs: the encoding model), so a transcode moves between those
   three, as CRuby's does: the ASCII bytes carry over and nothing else does.
   A sequence the source cannot hold (broken UTF-8, any byte >= 0x80 read as
   US-ASCII) is invalid, Encoding::InvalidByteSequenceError; a character the
   destination lacks (any non-ASCII one into ASCII-8BIT or US-ASCII, any
   byte >= 0x80 out of ASCII-8BIT) is undefined,
   Encoding::UndefinedConversionError; invalid: or undef: :replace puts the
   replacement there instead, U+FFFD into UTF-8 and "?" otherwise. The same
   encoding on both sides is the bytes, scrubbed under invalid: :replace. An
   encoding the model does not have (ISO-8859-1, UTF-16) leaves the bytes,
   which is what every earlier spinel answered for the whole method (#4439).
   The arguments are read as CRuby reads them, the options first. `npos` is
   how many positional ones the call passed: a destination passed as nil, or
   either one that is no Encoding and no String (nor converts to one through
   #to_str), is the TypeError; a name no encoding has is
   Encoding::ConverterNotFoundError, unless both name the same; an invalid:
   or undef: other than nil or :replace, a replace: that is no String or is
   broken UTF-8, raise as CRuby's options do. They were not read before:
   `s.encode(1)` and `s.encode("l")` answered the String unchanged. */
/* CRuby's Encoding#ascii_compatible?, for the encodings it answers false,
   by canonical name (sp_encoding_find's); Encoding.compatible? and the
   boxed Encoding's predicate ask it too (spinel_rt.h) */
int sp_enc_ascii_compat(const char *n) {
  static const char *const NOT[] = { "UTF-16", "UTF-16BE", "UTF-16LE", "UTF-32", "UTF-32BE", "UTF-32LE",
                                     "UTF-7", "IBM037", "ISO-2022-JP", "ISO-2022-JP-2", "ISO-2022-JP-KDDI",
                                     "CP50220", "CP50221", NULL };
  for (int i = 0; NOT[i]; i++) if (!strcmp(n, NOT[i])) return 0;
  return 1;
}
/* CRuby's Encoding#dummy?: the stateful and the byte-order-less ones -- the
   encodings above but the UTF-16 and UTF-32 variants with an order */
int sp_enc_dummy(const char *n) {
  static const char *const DUMMY[] = { "UTF-16", "UTF-32", "UTF-7", "IBM037", "ISO-2022-JP", "ISO-2022-JP-2",
                                       "ISO-2022-JP-KDDI", "CP50220", "CP50221", NULL };
  for (int i = 0; DUMMY[i]; i++) if (!strcmp(n, DUMMY[i])) return 1;
  return 0;
}
/* String#encode's newline options, read as CRuby's econv option preparation
   does: a `newline:` (:universal, :crlf, :cr or :lf) wins over the flags;
   otherwise each truthy flag (universal_newline:, crlf_newline:,
   cr_newline:, lf_newline:) adds its decorator, and more than one has no
   converter. Answers 0 for none, else 1 universal, 2 crlf, 3 cr, 4 lf. */
int sp_enc_newline_mode(sp_RbVal nl, sp_RbVal univ, sp_RbVal crlf, sp_RbVal cr, sp_RbVal lf) {
  static const char *const NAMES[] = { "universal", "crlf", "cr", "lf" };
  if (nl.tag != SP_TAG_NIL) {
    const char *sn = nl.tag == SP_TAG_SYM && sp_sym_name_fn ? sp_sym_name_fn((sp_sym)nl.v.i) : NULL;
    if (!sn) sp_raise_cls("ArgumentError", "unexpected value for newline option");
    for (int i = 0; i < 4; i++) if (!strcmp(sn, NAMES[i])) return i + 1;
    sp_raise_cls("ArgumentError", sp_sprintf("unexpected value for newline option: %s", sn));
  }
  sp_RbVal fl[4] = { univ, crlf, cr, lf };
  int mode = 0, n = 0;
  char names[96]; size_t nl_len = 0;
  names[0] = 0;
  for (int i = 0; i < 4; i++) {
    if (!(fl[i].tag != SP_TAG_NIL && !(fl[i].tag == SP_TAG_BOOL && !fl[i].v.b))) continue;
    mode = i + 1; n++;
    nl_len += (size_t)snprintf(names + nl_len, sizeof names - nl_len, "%s%s_newline", n > 1 ? "," : "", NAMES[i]);
  }
  if (n > 1) sp_raise_cls("Encoding::ConverterNotFoundError", sp_sprintf("code converter not found (%s)", names));
  return mode;
}
/* The newline decorator `mode` (sp_enc_newline_mode) over encode's answer:
   universal and lf read CRLF and CR as LF, crlf writes each LF as CRLF and
   cr as CR. The answer keeps the String's encoding. */
const char *sp_str_newline_apply(const char *s, int mode) {
  if (!mode || !s) return s;
  SP_GC_ROOT_STR(s);
  size_t n = sp_str_byte_len(s);
  int target = (mode == 1 || mode == 4) ? '\r' : '\n';
  if (!memchr(s, target, n)) return s;
  size_t alloc;
  if (mode == 2) {
    if (n > (SIZE_MAX - 1) / 2) sp_oom_die();
    alloc = n * 2 + 1;
  } else {
    alloc = n + 1;
  }
  char *buf = (char *)malloc(alloc);
  if (!buf) sp_oom_die();
  size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    char ch = s[i];
    if (mode == 1 || mode == 4) {
      if (ch == '\r') { buf[o++] = '\n'; if (i + 1 < n && s[i + 1] == '\n') i++; }
      else buf[o++] = ch;
    }
    else if (ch == '\n') {
      buf[o++] = '\r';
      if (mode == 2) buf[o++] = '\n';
    }
    else buf[o++] = ch;
  }
  const char *r = sp_str_from_bytes(buf, o);
  free(buf);
  if (sp_str_is_ascii7(s)) sp_str_mark_ascii7(r);
  if (sp_str_is_binary(s)) sp_str_as_binary(r);
  return r;
}
static int sp_enc_kw_replace(sp_RbVal v) {   /* `invalid: :replace` / `undef: :replace` */
  return v.tag == SP_TAG_SYM && sp_sym_name_fn && sp_sym_name_fn((sp_sym)v.v.i) &&
         !strcmp(sp_sym_name_fn((sp_sym)v.v.i), "replace");
}
/* A String argument as CRuby's StringValue takes it: a String, a shared
   String's bytes, or a user object's #to_str; anything else is the TypeError */
static const char *sp_enc_str_arg(sp_RbVal v) {
  const char *bytes = sp_rbval_string_bytes(v);
  if (bytes) return bytes;
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_str_fn) {
    SP_GC_ROOT_RBVAL(v);   /* across the user #to_str */
    const char *r = sp_String_cstr_nil(sp_obj_to_str_handle((int)v.cls_id, v.v.p));
    if (r) return r;
  }
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                       v.tag == SP_TAG_NIL ? "nil"
                                       : v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false")
                                       : sp_poly_class_name(v)));
  return NULL;
}
/* The encoding an encode argument names, by its own name, or the name as
   given where no encoding has it (*known 0) */
static const char *sp_enc_arg(sp_RbVal v, int *known) {
  int enc = v.tag == SP_TAG_ENCODING && v.v.s;
  const char *n = enc ? v.v.s : sp_enc_str_arg(v);
  const char *cn = sp_encoding_canon(n);
  *known = cn || enc;
  return cn ? cn : n;
}
static void sp_enc_opt_check(sp_RbVal v, const char *what) {
  if (v.tag != SP_TAG_NIL && !sp_enc_kw_replace(v))
    sp_raise_cls("ArgumentError", sp_sprintf("unknown value for %s character option", what));
}
/* n bytes at p, quoted as a conversion error shows them (String#dump of
   binary bytes) */
static const char *sp_enc_bytes_desc(const char *p, size_t n) {
  char *out = sp_str_alloc_raw(n * 4 + 3);
  size_t o = 0;
  out[o++] = '"';
  for (size_t k = 0; k < n; k++) {
    unsigned char c = (unsigned char)p[k];
    const char *e = c == '"' ? "\\\"" : c == '\\' ? "\\\\" : c == '\n' ? "\\n" : c == '\t' ? "\\t"
                  : c == '\r' ? "\\r" : c == '\f' ? "\\f" : c == '\v' ? "\\v" : c == '\a' ? "\\a"
                  : c == '\b' ? "\\b" : c == 27 ? "\\e" : NULL;
    if (e) { memcpy(out + o, e, 2); o += 2; }
    else if (c < 0x20 || c >= 0x7F) {
      static const char hex[] = "0123456789ABCDEF";
      out[o++] = '\\';
      out[o++] = 'x';
      out[o++] = hex[c >> 4];
      out[o++] = hex[c & 0xF];
    }
    else out[o++] = (char)c;
  }
  out[o++] = '"';
  out[o] = 0;
  sp_str_set_len(out, o);
  return out;
}
/* The UTF-8 character at p (w bytes) as U+XXXX */
static const char *sp_enc_cp_desc(const unsigned char *p, size_t w) {
  unsigned cp = p[0];
  if (w == 2) cp = ((p[0] & 0x1Fu) << 6) | (p[1] & 0x3Fu);
  else if (w == 3) cp = ((p[0] & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
  else if (w == 4) cp = ((p[0] & 0x07u) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3Fu);
  return sp_sprintf("U+%04X", cp);
}
/* n bytes at p as a String, binary where the source is ASCII-8BIT */
static const char *sp_enc_bytes_str(const char *p, size_t n, int binary) {
  char *out = sp_str_alloc_raw(n + 1);
  memcpy(out, p, n);
  out[n] = 0;
  sp_str_set_len(out, n);
  return binary ? sp_str_as_binary(out) : out;
}
/* Stages the Array the error's readers read from, on the xkey slot: [source
   name, destination name, the n bytes of the character or bytes (binary when
   asked), the byte that cut a sequence short or nil, whether the String
   ended inside a sequence]. */
void sp_enc_stage_info(const char *sn, const char *dn, const char *bytes, size_t n, int binary,
                       const char *again, int incomplete) {
  SP_GC_ROOT_STR(again);
  sp_PolyArray *info = sp_PolyArray_new();
  SP_GC_ROOT(info);
  sp_PolyArray_push(info, sp_box_str_new(sp_str_dup(sn)));
  sp_PolyArray_push(info, sp_box_str_new(sp_str_dup(dn)));
  sp_PolyArray_push(info, sp_box_str_new(sp_enc_bytes_str(bytes, n, binary)));
  sp_PolyArray_push(info, again ? sp_box_str_new(again) : sp_box_nil());
  sp_PolyArray_push(info, sp_box_bool(incomplete));
  sp_pending_exc_key = sp_box_poly_array(info);
  sp_pending_exc_flags |= 2;
}
/* The conversion error at s[i] (w bytes, of bl): the bytes quoted, or the
   character as U+XXXX, rooted while the message is built. The error's
   readers (source_encoding_name, error_char, error_bytes, ...) read from
   the Array sp_enc_stage_info stages. */
static void sp_enc_raise_at(const char *s, size_t i, size_t w, size_t bl, int bad, int from, int to,
                            const char *sn, const char *dn) {
  unsigned char b = (unsigned char)s[i];
  const char *d = !bad && from == SP_STR_UTF8 ? sp_enc_cp_desc((const unsigned char *)s + i, w)
                : sp_enc_bytes_desc(s + i, bad && from == SP_STR_UTF8 ? w : 1);
  SP_GC_ROOT_STR(d);
  const char *msg = NULL;
  SP_GC_ROOT_STR(msg);  /* the following byte can allocate after formatting */
  const char *again = NULL;
  int incomplete = 0;
  if (bad && from == SP_STR_US_ASCII) msg = sp_sprintf("%s on US-ASCII", d);
  else if (bad) {
    /* a lead byte cut short names what cut it, or that the String ended */
    int lead = b >= 0xC2 && b <= 0xF4;
    if (!lead) msg = sp_sprintf("%s on UTF-8", d);
    else if (i + w >= bl) { msg = sp_sprintf("incomplete %s on UTF-8", d); incomplete = 1; }
    else {
      const char *nx = sp_enc_bytes_desc(s + i + w, 1);
      SP_GC_ROOT_STR(nx);
      msg = sp_sprintf("%s followed by %s on UTF-8", d, nx);
      again = sp_enc_bytes_str(s + i + w, 1, 1);
    }
  } else if (from == SP_STR_BINARY && to == SP_STR_US_ASCII) {
    sn = "ASCII-8BIT"; dn = "UTF-8";   /* the hop that failed */
    msg = sp_sprintf("%s to UTF-8 in conversion from ASCII-8BIT to UTF-8 to US-ASCII", d);
  } else
    msg = sp_sprintf("%s from %s to %s", d, sn, dn);
  SP_GC_ROOT_STR(again);
  sp_enc_stage_info(sn, dn, s + i, from == SP_STR_UTF8 ? w : 1, bad || from == SP_STR_BINARY, again, incomplete);
  sp_raise_cls(bad ? "Encoding::InvalidByteSequenceError" : "Encoding::UndefinedConversionError", msg);
}
static const char *sp_str_xml_escape_bytes(const char *s, int attr, int refs, int to) {
  SP_GC_ROOT_STR(s);
  size_t n = sp_str_byte_len(s);
  if (n > (SIZE_MAX - 3) / 6) sp_oom_die();
  char *buf = (char *)malloc(n * 6 + 3);
  if (!buf) sp_oom_die();
  size_t o = 0;
  if (attr) buf[o++] = '"';
  for (size_t i = 0; i < n; i++) {
    if (refs && (unsigned char)s[i] >= 0x80) {
      uint32_t cp;
      i += sp_utf8_decode(s + i, &cp) - 1;
      o += (size_t)snprintf(buf + o, n * 6 + 3 - o, "&#x%X;", (unsigned)cp);
      continue;
    }
    const char *e = s[i] == '&' ? "&amp;" : s[i] == '<' ? "&lt;" : s[i] == '>' ? "&gt;"
                  : !attr ? NULL : s[i] == '"' ? "&quot;" : s[i] == '\'' ? "&apos;" : NULL;
    if (e) { size_t l = strlen(e); memcpy(buf + o, e, l); o += l; }
    else buf[o++] = s[i];
  }
  if (attr) buf[o++] = '"';
  const char *r = sp_str_from_bytes(buf, o);
  free(buf);
  return sp_str_apply_encoding(r, to);
}

const char *sp_str_encode(const char *s, int npos, sp_RbVal dst, sp_RbVal src,
                          sp_RbVal invalid, sp_RbVal undef, sp_RbVal replace) {
  return sp_str_encode_xml(0, s, npos, dst, src, invalid, undef, replace);
}
const char *sp_str_encode_xml(int xml, const char *s, int npos, sp_RbVal dst, sp_RbVal src,
                          sp_RbVal invalid, sp_RbVal undef, sp_RbVal replace) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_RBVAL(dst); SP_GC_ROOT_RBVAL(src); SP_GC_ROOT_RBVAL(replace);
  if (!s) sp_nil_recv("encode");
  sp_enc_opt_check(invalid, "invalid");
  sp_enc_opt_check(undef, "undefined");
  const char *repl = replace.tag == SP_TAG_NIL ? NULL : sp_enc_str_arg(replace);
  SP_GC_ROOT_STR(repl);
  /* Encoding names can run to_str and mutate the selected replacement. */
  if (repl && ((npos > 0 && dst.tag == SP_TAG_OBJ && dst.cls_id >= 0) ||
               (npos > 1 && src.tag == SP_TAG_OBJ && src.cls_id >= 0)))
    repl = sp_str_dup(repl);
  sp_int bad_len;
  if (repl && !sp_str_is_binary(repl) &&
      sp_str_scrub_bad(repl, (sp_int)sp_str_byte_len(repl), 0, &bad_len) < (sp_int)sp_str_byte_len(repl))
    sp_raise_cls("ArgumentError", sp_sprintf("replacement string is broken: %s as UTF-8", sp_str_dump(repl)));
  const char *own = sp_str_is_binary(s) ? "ASCII-8BIT" : sp_str_ascii_name(s) ? "US-ASCII" : "UTF-8";
  int dk = 1, sk = 1;
  /* With no destination, use the default internal encoding if set. */
  const char *dn = npos >= 1 ? sp_enc_arg(dst, &dk) : sp_enc_default_int ? sp_enc_default_int : own;
  SP_GC_ROOT_STR(dn);
  const char *sn = npos >= 2 && src.tag != SP_TAG_NIL ? sp_enc_arg(src, &sk) : own;
  SP_GC_ROOT_STR(sn);
  if (xml && (!dk || !sk || sp_encoding_mode(sn) < 0 || sp_encoding_mode(dn) < 0))
    sp_raise_cls("NotImplementedError", "String#encode with xml: supports UTF-8, US-ASCII and ASCII-8BIT");
  if (!dk || !sk) {
    /* the same name twice converts nothing; CRuby answers the bytes, as binary */
    if (!strcasecmp(dn, sn)) return sp_str_apply_encoding(sp_str_dup(s), SP_STR_BINARY);
    sp_raise_cls("Encoding::ConverterNotFoundError",
                 sp_sprintf("code converter not found (%s to %s)", sn, dn));
  }
  int from = sp_encoding_mode(sn), to = sp_encoding_mode(dn);
  /* a replace: without invalid: :replace puts the replacement in for an
     undefined character too, as CRuby's option reading does */
  int inv_rep = sp_enc_kw_replace(invalid), undef_rep = sp_enc_kw_replace(undef) || (repl && !inv_rep);
  if (!npos && strcmp(sn, dn)) inv_rep = undef_rep = 1;
  /* An encoding the model does not have: the bytes are the answer only for
     ASCII between two encodings that hold it as ASCII. Anything else needs
     that encoding's tables, and answering the bytes unchanged (as every
     spinel before this did) was a wrong answer: "hé".encode("ISO-8859-1")
     is "h\xE9" in CRuby, and even one encoding named twice reads the bytes
     as that encoding's characters, which are not UTF-8's. encode answers a
     new String even where nothing changes, tagged as a known destination
     names it. */
  size_t bl = sp_str_byte_len(s);
  int ascii = sp_str_is_ascii7(s) || sp_bytes_all_ascii(s, bl);
  if (from < 0 || to < 0) {
    /* (an empty String has no bytes in any encoding) */
    int empty = !bl && (!repl || sp_str_ascii_only(repl));
    if (!empty && !(ascii && sp_enc_ascii_compat(sn) && sp_enc_ascii_compat(dn)))
      sp_raise_cls("NotImplementedError",
                   sp_sprintf("String#encode from %s to %s: spinel has UTF-8, ASCII-8BIT and "
                              "US-ASCII only", sn, dn));
    const char *t = sp_str_dup(s);
    if (ascii) sp_str_mark_ascii7(t);
    return sp_str_apply_encoding(t, to);
  }
  sp_int nlen = 0, nb = (from == SP_STR_UTF8 && !ascii) ? sp_str_scrub_bad(s, (sp_int)bl, 0, &nlen) : (sp_int)bl;
  /* A byte-preserving conversion escapes markup without validating the
     input. A UTF-8 character outside the destination becomes a reference. */
  if (xml) {
    if (from == to || ascii) return sp_str_xml_escape_bytes(s, xml == 2, 0, to);
    if (from == SP_STR_UTF8) {
      if (nb < (sp_int)bl) sp_enc_raise_at(s, nb, nlen, bl, 1, from, to, sn, dn);
      return sp_str_xml_escape_bytes(s, xml == 2, 1, to);
    }
  }
  if (from == to) {
    /* the bytes, tagged as the encoding they are named in (a binary
       "\xC3\xA9" encoded from UTF-8 to UTF-8 is U+00E9); invalid: :replace
       scrubs them. Its replacement has to suit that encoding, which CRuby
       looks at unless the String is already clean in it: when there is
       something to replace, or the String is tagged otherwise */
    int dirty = from == SP_STR_UTF8 ? nb < (sp_int)bl : from == SP_STR_US_ASCII && !ascii;
    if (inv_rep && repl && !sp_str_ascii_only(repl) && sp_str_encoding_mode_of(repl) != from &&
        (dirty || from == SP_STR_US_ASCII || from != sp_encoding_mode(own)))
      sp_raise_cls("Encoding::CompatibilityError",
                   sp_sprintf("incompatible character encodings: %s and %s",
                              from == SP_STR_BINARY ? "BINARY (ASCII-8BIT)" : sn,
                              sp_str_is_binary(repl) ? "BINARY (ASCII-8BIT)" : "UTF-8"));
    /* A same-encoding copy preserves invalid bytes unless the
       caller requested replacement, including broken US-ASCII. */
    if (!inv_rep || !dirty) {
      const char *t = sp_str_dup(s);
      if (ascii) sp_str_mark_ascii7(t);
      return sp_str_apply_encoding(t, to);
    }
    if (from == SP_STR_UTF8) return sp_str_as_text(sp_str_scrub_utf8(s, repl));
    /* US-ASCII scrubs each byte >= 0x80, in the walk below */
  }
  if (ascii) {
    const char *t = sp_str_dup(s);
    sp_str_mark_ascii7(t);
    return sp_str_apply_encoding(t, to);
  }
  const char *r = repl ? repl : to == SP_STR_UTF8 ? "\xEF\xBF\xBD" : "?";
  size_t rl = repl ? sp_str_byte_len(repl) : strlen(r);
  /* a replacement goes in as the destination holds it, which only ASCII
     does across encodings; CRuby converts it as it opens the converter,
     which ASCII text between these encodings never needs */
  if (from != to && repl && !sp_str_ascii_only(repl) && sp_str_encoding_mode_of(repl) != to)
    sp_raise_cls("Encoding::ConverterNotFoundError",
                 sp_sprintf("code converter not found (%s to %s)", sn, dn));
  size_t cap = bl + 1, o = 0;
  char *out = (char *)malloc(cap);
  if (!out) sp_oom_die();
  for (size_t i = 0; i < bl; ) {
    unsigned char b = (unsigned char)s[i];
    if (b < 0x80) { if (o + 1 >= cap) { cap *= 2; out = (char *)realloc(out, cap); if (!out) sp_oom_die(); } out[o++] = (char)b; i++; continue; }
    size_t w = 1;
    int bad = from == SP_STR_US_ASCII;   /* a high byte read as US-ASCII is no character */
    if (from == SP_STR_UTF8) {
      bad = (sp_int)i == nb;
      w = bad ? (size_t)nlen : (size_t)sp_utf8_advance(s + i);
    }
    if (bad ? !inv_rep : !undef_rep) {
      free(out);
      sp_enc_raise_at(s, i, w, bl, bad, from, to, sn, dn);
    }
    while (o + rl + 1 >= cap) { cap *= 2; out = (char *)realloc(out, cap); if (!out) sp_oom_die(); }
    memcpy(out + o, r, rl); o += rl;
    i += w;
    if (from == SP_STR_UTF8 && (sp_int)i > nb) nb = sp_str_scrub_bad(s, (sp_int)bl, (sp_int)i, &nlen);
  }
  char *res = sp_str_alloc_raw(o + 1);
  memcpy(res, out, o); res[o] = 0; sp_str_set_len(res, o);
  free(out);
  return sp_str_apply_encoding(res, to);
}
const char *sp_str_encode_dflt(const char *s) {
  if (!sp_enc_default_int) return sp_str_dup(s);
  return sp_str_encode(s, 0, sp_box_nil(), sp_box_nil(), sp_box_nil(), sp_box_nil(), sp_box_nil());
}
/* String#encode! on `s`, given the String encode answered for it (`t`). The
   same bytes retag `s` in place, which every name for the String sees, and
   answer it. New bytes (a replacement under invalid: or undef:) would have
   to move into the String, and a String that is not shared by reference has no place to put them that its other names would
   see: that is NotImplementedError rather than an answer only one name
   holds (such a String is a handle, or has one slot
   that takes the bytes back: sp_str_encode_slot). A String in an encoding
   the model does not have keeps its tag, as force_encoding to one does. */
const char *sp_str_encode_into(const char *s, const char *t) {
  size_t n = sp_str_byte_len(s);
  if (n != sp_str_byte_len(t) || memcmp(s, t, n))
    sp_raise_cls("NotImplementedError",
                 "String#encode! that replaces characters is not supported on this String "
                 "(one held in a variable supports it); write `s = s.encode(...)`");
  return sp_str_apply_encoding(s, sp_str_encoding_mode_of(t));
}
/* The same for a String whose single slot takes it back (no other name
   sees it): the String,
   retagged, or the new bytes */
const char *sp_str_encode_slot(const char *s, const char *t) {
  size_t n = sp_str_byte_len(s);
  if (n != sp_str_byte_len(t) || memcmp(s, t, n)) return t;
  return sp_str_apply_encoding(s, sp_str_encoding_mode_of(t));
}
/* The same on a shared String handle, which takes new bytes itself */
void sp_String_encode_into(sp_String *h, const char *t) {
  SP_GC_ROOT(h); SP_GC_ROOT_STR(t);
  const char *s = sp_String_cstr(h);
  size_t n = sp_str_byte_len(t);
  if (n != sp_str_byte_len(s) || memcmp(s, t, n)) sp_String_set_bin(h, t);
  sp_String_force_encoding(h, sp_str_encoding_mode_of(t));
}

/* ---- Warning module: category flags (Warning[] / Warning[]=) ----
   CRuby's defaults with no -W flag: only :experimental starts on. Kernel#warn
   consults these through sp_warning_enabled when a literal `category:` is
   given, so `Warning[:deprecated] = true` really un-suppresses those. */
static const char *const sp_warn_cats[] = {
  "deprecated", "experimental", "performance", "strict_unused_block", NULL
};
static sp_bool sp_warn_flags[4] = { 0, 1, 0, 0 };

static int sp_warning_cat_idx(const char *cat) {
  for (int i = 0; sp_warn_cats[i]; i++)
    if (strcmp(cat, sp_warn_cats[i]) == 0) return i;
  return -1;
}
sp_bool sp_warning_aref(const char *cat) {
  int i = sp_warning_cat_idx(cat);
  if (i < 0) sp_raise_cls("ArgumentError", sp_sprintf("unknown category: %s", cat));
  return sp_warn_flags[i];
}
void sp_warning_aset(const char *cat, sp_bool v) {
  int i = sp_warning_cat_idx(cat);
  if (i < 0) sp_raise_cls("ArgumentError", sp_sprintf("unknown category: %s", cat));
  sp_warn_flags[i] = v;
}
/* Kernel#warn's guard: an unknown name answers "print it" (the category
   validity is the caller's ArgumentError, raised before this is consulted). */
sp_bool sp_warning_enabled(const char *cat) {
  int i = sp_warning_cat_idx(cat);
  return i < 0 ? 1 : sp_warn_flags[i];
}
/* Warning.categories: the category name at index i, NULL past the end */
const char *sp_warning_category(int i) {
  return i >= 0 && i < (int)(sizeof sp_warn_cats / sizeof *sp_warn_cats) ? sp_warn_cats[i] : NULL;
}
/* Warning.warn: the message as-is (no newline appended), to stderr. */
void sp_warning_warn(const char *msg) {
  if (msg) fputs(msg, stderr);
}

/* FrozenError for a store into a frozen Array: the receiver is staged for
   FrozenError#receiver and its inspect ends the message, as CRuby's
   "can't modify frozen Array: [1, 2]" does (#4924). */
/* The prefix that names a frozen value's class: an instance of a program's
   subclass of Array, Hash or String is boxed as the builtin, and its class
   is the subclass (sp_bsub_cls_fn), which CRuby's message names ("can't
   modify frozen MyA: [5]"); any other value keeps `what` */
const char *sp_frozen_what(sp_RbVal v, const char *what) {
  if (sp_bsub_cls_fn && sp_obj_cls_name_fn && v.tag == SP_TAG_OBJ && v.cls_id < 0 && v.v.p) {
    int k = sp_bsub_cls_fn(v);
    const char *n = k >= 0 ? sp_obj_cls_name_fn(k) : NULL;
    if (n) return sp_str_concat(&("\xff" "can't modify frozen ")[1], n);
  }
  return what;
}
void sp_raise_frozen_array_rv(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  const char *what = sp_frozen_what(v, &("\xff" "can't modify frozen Array")[1]);
  SP_GC_ROOT_STR(what);
  const char *msg = what;
  if (sp_poly_inspect_fn) {
    const char *ins = sp_poly_inspect_fn(v); SP_GC_ROOT_STR(ins);
    msg = sp_str_concat3(what, &("\xff" ": ")[1], ins);
  }
  SP_GC_ROOT_STR(msg);
  sp_exc_stage_recv(v);
  sp_raise_cls("FrozenError", msg);
}

SP_NOINLINE SP_COLD void sp_raise_frozen_array_at(void *a, int cls_id) {
  sp_raise_frozen_array_rv(sp_box_obj(a, cls_id));
}

SP_NOINLINE SP_COLD void sp_raise_frozen_array_v(sp_RbVal v) {
  sp_raise_frozen_array_rv(v);
}

/* The roots the runtime itself holds, marked from the generated TU's
   sp_re_mark_globals at each collection: the regex registers, ARGV and
   ARGF, the top-level self, and the proc calling convention's side channel.
   That channel holds boxed values with nothing else pointing at them: a proc
   writes its result to _sp_proc_poly_ret and returns, and the caller reads it
   back after, with an allocation in between (the push it is on its way to);
   the arguments are the same on the way in. A slot keeps its value after its
   reader is done, so it can name a freed object by the next cycle: the
   scratch marker skips a slab slot that is free. Here rather than in the
   header, every program compiled its own copy of these marks, with each
   sp_mark_string inlined: the marker was the largest function a small
   program compiled. Under verify, each group is named as the generated
   marker names its own (#3404). */
#include "sp_gc.h"
#include "sp_re.h"
#include "sp_argf.h"
#include "sp_proc.h"
void sp_mark_rt_roots(void) {
#define SP_RT_PHASE(x) do { if (sp_gc_verify_on()) sp_gc_dbg_phase = (x); } while (0)
  SP_RT_PHASE("globals:regex");
  sp_mark_string(sp_re_last_str);
  for (int i = 0; i < 10; i++) sp_mark_string(sp_re_captures[i]);
  sp_re_mark_late_groups();
  sp_mark_string(sp_re_match_str);
  sp_mark_string(sp_re_match_pre);
  sp_mark_string(sp_re_match_post);
  SP_RT_PHASE("globals:argv");
  for (sp_int i = 0; i < sp_argv.len; i++) sp_mark_string(sp_argv.data[i]);
  if (sp_argv_array_cache) sp_gc_mark(sp_argv_array_cache);
  if (sp_argv_poly_cache) sp_gc_mark(sp_argv_poly_cache);
  if (sp_loaded_features_cache) sp_gc_mark(sp_loaded_features_cache);
  if (sp_load_path_cache) sp_gc_mark(sp_load_path_cache);
  if (sp_main_obj) sp_gc_mark(sp_main_obj);   /* top-level self */
  sp_mark_string(sp_argf_obj.fname);   /* the file ARGF took off ARGV */
  SP_RT_PHASE("globals:proc-channel");
  sp_mark_rbval_scratch(_sp_proc_poly_ret);
  sp_mark_rbval_scratch(_sp_proc_kwnone);
  for (int i = 0; i < SP_PROC_ARG_SLOTS; i++) sp_mark_rbval_scratch(_sp_proc_poly_args[i]);
  if (_sp_proc_poly_wide) sp_gc_mark(_sp_proc_poly_wide);
#undef SP_RT_PHASE
}

/* The run-time half of a unit's symbol table (sp_DsymTab, lib/sp_gc.h). The
   generated TU owns the table, finds a static name itself and hands a miss
   here; every program compiled its own copy of this code before, whether it
   minted a Symbol or not.

   A full pool moves to a heap block twice the size: answering an existing id
   for a new name made two Symbols one. The block it leaves is kept: a Thread
   that read the pool's address before the move still finds its Symbol's name
   there, and the heap blocks left behind sum to less than the one in use.

   The pool is found by name through the index, whose slot is published by a
   release store of its index word, after its hash is written; a 32-bit word,
   which a 32-bit target stores atomically without libatomic. The index is
   kept at most half full; when an entry would pass that, a new index twice
   the size is built from the old one and its address stored in the table.
   The mask travels inside the block, so a reader that loads the address has
   the mask that goes with it. With Threads the block left behind is kept, as
   the pool's are: a reader may still be probing it, and finding nothing there
   sends it to the locked add, which looks again in the current index.

   With Threads an add takes the table's lock: two workers that made a new
   Symbol at once both stored it in the same slot. Nothing allocates and
   nothing polls a safepoint while it is held, so a collection never waits on
   a worker that waits for the lock. A lookup takes no lock: it loads the
   index's address, then each slot it probes. An entry is stored in the pool,
   and the count that covers it, before its slot is published, so a reader
   that sees the slot sees the pool block holding the entry. */
#ifdef SP_THREADS
#define SP_DSYM_LD(p) SP_ATOMIC_LOAD(p, __ATOMIC_ACQUIRE)
#define SP_DSYM_ST(p, v) SP_ATOMIC_STORE(p, v, __ATOMIC_RELEASE)
#define SP_DSYM_OOM(t) do { sp_mutex_rt_unlock(&(t)->mu); sp_raise_cls("NoMemoryError", "failed to grow the symbol table"); } while (0)
#else
#define SP_DSYM_LD(p) (*(p))
#define SP_DSYM_ST(p, v) ((void)(*(p) = (v)))
#define SP_DSYM_OOM(t) sp_raise_cls("NoMemoryError", "failed to grow the symbol table")
#endif

static SP_NOINLINE SP_COLD void sp_dsym_syms_grow(sp_DsymTab *t) {
  int nc = t->cap > 0 ? t->cap * 2 : 64;
  const char **np = (const char **)malloc(sizeof(*np) * (size_t)nc);
  if (!np) SP_DSYM_OOM(t);
  memcpy(np, t->syms, sizeof(*np) * (size_t)t->n);
  SP_DSYM_ST(&t->syms, np);
  t->cap = nc;
}

static SP_NOINLINE SP_COLD void sp_dsym_ix_grow(sp_DsymTab *t) {
  uint32_t *o = t->ix;
  uint32_t om = o[0], nm = om * 2u + 1u;
  uint32_t *nx = (uint32_t *)calloc(1u + 2u * ((size_t)nm + 1u), sizeof(uint32_t));
  if (!nx) SP_DSYM_OOM(t);
  nx[0] = nm;
  for (uint32_t i = 0; i <= om; i++) {
    uint32_t d = o[1 + 2 * i];
    if (d) {
      uint32_t hh = o[2 + 2 * i], j = hh & nm;
      while (nx[1 + 2 * j]) j = (j + 1) & nm;
      nx[2 + 2 * j] = hh;
      nx[1 + 2 * j] = d;
    }
  }
  SP_DSYM_ST(&t->ix, nx);
#ifndef SP_THREADS
  if (o != t->ix0) free(o);
#endif
}

/* Called with the lock held (or without Threads): the index it writes is the
   current one, and only a writer stores into it. */
static void sp_dsym_ix_put(sp_DsymTab *t, int id, uint32_t h) {
  uint32_t *ix = t->ix;
  uint32_t m = ix[0], i = h & m;
  while (ix[1 + 2 * i]) i = (i + 1) & m;
  ix[2 + 2 * i] = h;
  SP_DSYM_ST(&ix[1 + 2 * i], (uint32_t)(id + 1));
}

/* The pool index of the name s[0,n) whose hash is h, or -1. */
static inline int sp_dsym_find(sp_DsymTab *t, const char *s, size_t n, uint32_t h) {
  uint32_t *ix = SP_DSYM_LD(&t->ix);
  uint32_t m = ix[0], i = h & m;
  for (;;) {
    uint32_t d = SP_DSYM_LD(&ix[1 + 2 * i]);
    if (!d) return -1;
    if (ix[2 + 2 * i] == h) {
      int id = (int)d - 1;
      const char *c = SP_DSYM_LD(&t->syms)[id];
      if (sp_str_byte_len(c) == n && memcmp(c, s, n) == 0) return id;
    }
    i = (i + 1) & m;
  }
}

/* A miss copies the name into the pool. A copy made by sp_str_alloc can
   collect the String being copied when nothing else holds it
   (`(a + b).to_sym`), and the name cannot be named as a root: it may be a
   bare C literal, and a root's mark reads the byte in front of its string.
   So the pool's String is allocated by sp_str_alloc_nogc, which is for a
   pointer that cannot be rooted. With Threads it is made before the lock is
   taken, and under the lock the current index is searched again: another
   Thread may have made the same name meanwhile, and one name is one Symbol.
   The index grows before the entry is stored, so a failed growth leaves no
   entry the index cannot find. */
#ifdef SP_THREADS
extern int (*sp_stack_headroom_low_fn)(void);   /* lib/sp_slab.c, set by sp_fiber_fault_arm */
extern void (*sp_stack_too_deep_fn)(void);
static SP_NOINLINE int sp_dsym_add(sp_DsymTab *t, const char *s, size_t n, uint32_t h) {
  /* (raised here, ahead of the lock and of a growth's malloc) */
  if (SP_UNLIKELY(sp_stack_headroom_low_fn && sp_stack_headroom_low_fn())) sp_stack_too_deep_fn();
  char *e = sp_str_alloc_nogc(n);
  if (n) memcpy(e, s, n);
  sp_mutex_rt_lock(&t->mu);
  int f = sp_dsym_find(t, e, n, h);
  if (f >= 0) { sp_mutex_rt_unlock(&t->mu); return f; }
  if (t->n >= t->cap) sp_dsym_syms_grow(t);
  if ((uint32_t)t->n + 1u > ((uint32_t)t->ix[0] + 1u) / 2u) sp_dsym_ix_grow(t);
  int id = t->n;
  t->syms[id] = e;
  SP_ATOMIC_STORE(&t->n, id + 1, __ATOMIC_RELEASE);
  sp_dsym_ix_put(t, id, h);
  sp_mutex_rt_unlock(&t->mu);
  return id;
}
#else
static inline int sp_dsym_add(sp_DsymTab *t, const char *s, size_t n, uint32_t h) {
  if (t->n >= t->cap) sp_dsym_syms_grow(t);
  if ((uint32_t)t->n + 1u > ((uint32_t)t->ix[0] + 1u) / 2u) sp_dsym_ix_grow(t);
  char *d = sp_str_alloc_nogc(n);
  if (n) memcpy(d, s, n);
  int id = t->n++;
  t->syms[id] = d;
  sp_dsym_ix_put(t, id, h);
  return id;
}
#endif

/* The symbol hash: FNV-1a over the name's bytes, then a short avalanche so
   the low bits a table mask keeps depend on every byte ("a1".."a2000" differ
   only at the end). The compiler lays a unit's static table out with its own
   copy (src/codegen.c's sym_hash_n), so the two must stay identical. */
static inline uint32_t sp_dsym_hash(const char *s, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) { h ^= (unsigned char)s[i]; h *= 16777619u; }
  h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15;
  return h;
}

/* Byte-exact interning: a name may hold a NUL, which strcmp cannot see past.
   The stored entries carry their length (a 0xf1 struct entry in its header,
   a 0xff literal through strlen, a dyn entry through its heap header), so
   sp_str_byte_len answers for all three. It is asked only of a candidate
   whose hash matched. A static slot holds the name's hash in its high half
   and its id + 1 in its low half (0 is empty); the compiler laid the table
   out at most half full, so every probe ends at an empty slot. */
int sp_dsym_first = INT_MAX;
sp_sym sp_dsym_intern(sp_DsymTab *t, const char *s, size_t n) {
  uint32_t h = sp_dsym_hash(s, n);
  if (t->htab) {
    uint32_t m = t->hmask, i = h & m;
    uint64_t e;
    while ((e = t->htab[i]) != 0) {
      if ((uint32_t)(e >> 32) == h) {
        int id = (int)(uint32_t)e - 1;
        const char *c = t->names[id];
        if (sp_str_byte_len(c) == n && memcmp(c, s, n) == 0) return (sp_sym)id;
      }
      i = (i + 1) & m;
    }
  }
  int f = sp_dsym_find(t, s, n, h);
  __atomic_store_n(&sp_dsym_first, t->base, __ATOMIC_RELAXED);
  return (sp_sym)(t->base + (f >= 0 ? f : sp_dsym_add(t, s, n, h)));
}

/* The pool's names are byte views (sp_str_alloc_nogc) only the table holds:
   the unit's root marker marks them through here. */
void sp_dsym_mark(sp_DsymTab *t) {
  for (int i = 0; i < t->n; i++) sp_mark_string(t->syms[i]);
}
#undef SP_DSYM_LD
#undef SP_DSYM_ST
#undef SP_DSYM_OOM
