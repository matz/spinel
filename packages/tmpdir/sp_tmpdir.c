/* sp_tmpdir.c -- Dir.tmpdir's candidates for the `tmpdir` spin package. */
#include "spinel/runtime.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <limits.h>
#if defined(_WIN32)
#include <windows.h>
#endif

/* CRuby's Dir.tmpdir does not hand back a candidate unseen: one that does
   not exist, is not a directory, or cannot be written is not usable, and
   neither is one that is world-writable without the sticky bit. The next
   candidate is tried. Returning it raw only moved the failure to the
   mkdir, with an error naming a path the program never chose.

   The verdict, in the order tmpdir.rb checks: 0 usable, 1 cannot be
   stat'ed (passed over without a word), 2 not a directory, 3 not
   writable, 4 world-writable and not sticky. Dir.tmpdir warns on 2-4. */
sp_int sp_Dir_tmpdir_check(const char *p) {
  struct stat st;
  if (stat(p, &st) != 0) return 1;
  if (!S_ISDIR(st.st_mode)) return 2;
  if (access(p, W_OK) != 0) return 3;
  if ((st.st_mode & 0002) && !(st.st_mode & S_ISVTX)) return 4;
  return 0;
}

/* CRuby runs each candidate through File.expand_path before handing it
   back, so what the caller gets is absolute and lexically clean. macOS
   sets $TMPDIR in exactly the form that shows the difference --
   "/var/folders/.../T/" -- and returning it raw put that trailing
   separator into every path built on it. "/T//foo" opens the same file,
   but File.dirname of it is "/T/", which is not the string Dir.tmpdir
   answered, and that comparison is the one Dir.mktmpdir's own parent
   check makes. A relative $TMPDIR is worse than cosmetic: the answer
   stops naming the same directory the moment the process chdirs.

   The resolution is LEXICAL, which is what expand_path does: "a/../b" is
   "b" without asking the filesystem whether "a" was a symlink pointing
   somewhere else. `~` is the one form not expanded: a literal "~/tmp"
   becomes "<cwd>/~/tmp", which is not a directory that exists, so the
   usability check on the expanded path rejects it and the next candidate
   is tried. */
const char *sp_Dir_tmpdir_expand(const char *p) {
  char raw[PATH_MAX];
  size_t n = 0;
#if defined(_WIN32)
  /* "/x" is the current drive's, as File.expand_path answers it: an MSYS2
     $TMPDIR of "/tmp" is not the directory a native program finds there */
  if ((p[0] == '/' || p[0] == '\\') && p[1] != '/' && p[1] != '\\') {
    /* "C:" or "//server/share" before it */
    size_t rn = getcwd(raw, sizeof(raw)) ? sp_file_path_root_len(raw) : 0;
    if (rn > 1) n = rn - (SP_FILE_PATH_SEP(raw[rn - 1]) ? 1 : 0);
  }
  else if (!sp_file_path_root_len(p)) {
#else
  if (p[0] != '/') {
#endif
    if (!getcwd(raw, sizeof(raw)))
      sp_raise_cls("ArgumentError", "cannot expand a relative TMPDIR: getcwd failed");
    n = strlen(raw);
    if (n + 1 >= sizeof(raw)) sp_raise_cls("ArgumentError", "tmpdir path too long");
    raw[n++] = '/';
  }
  size_t pn = strlen(p);
  if (n + pn >= sizeof(raw)) sp_raise_cls("ArgumentError", "tmpdir path too long");
  memcpy(raw + n, p, pn);
  n += pn;
  raw[n] = '\0';
#if defined(_WIN32)
  /* %TMP% and %TEMP% are "C:\..."; expand_path answers them with '/' */
  for (size_t i = 0; i < n; i++) if (raw[i] == '\\') raw[i] = '/';
#endif

  /* Walk the components, dropping "" and "." and popping on "..". The
     output always starts at the root, so a ".." there is dropped rather
     than climbing above it -- "/.." is "/", as it is on the filesystem. */
  char out[PATH_MAX];
  size_t len = 0;
#if defined(_WIN32)
  /* a drive's root ("C:/") or a share's ("//server/share/") is kept: ".."
     stops at it, and the walk starts after it */
  size_t floor = 0, i0 = 0, rn = sp_file_path_root_len(raw);
  int share = rn > 2 && raw[0] == '/' && raw[1] == '/';
  if (rn > 1) { len = floor = i0 = rn - (raw[rn - 1] == '/' ? 1 : 0); memcpy(out, raw, len); }
  for (size_t i = i0; i < n; ) {
#else
  for (size_t i = 0; i < n; ) {
#endif
    while (i < n && raw[i] == '/') i++;
    size_t b = i;
    while (i < n && raw[i] != '/') i++;
    size_t clen = i - b;
    if (clen == 0) continue;
    if (clen == 1 && raw[b] == '.') continue;
    if (clen == 2 && raw[b] == '.' && raw[b + 1] == '.') {
#if defined(_WIN32)
      while (len > floor && out[len - 1] != '/') len--;
      if (len > floor) len--;   /* drop the separator too */
#else
      while (len > 0 && out[len - 1] != '/') len--;
      if (len > 0) len--;   /* drop the separator too */
#endif
      continue;
    }
    out[len++] = '/';
    memcpy(out + len, raw + b, clen);
    len += clen;
  }
#if defined(_WIN32)
  if (len == floor && !share) out[len++] = '/';   /* every component cancelled: the root ("//server/share" as it is) */
#else
  if (len == 0) out[len++] = '/';   /* every component cancelled: the root */
#endif

  char *r = sp_str_alloc_raw(len + 1);
  memcpy(r, out, len);
  r[len] = '\0';
  sp_str_set_len(r, len);
  return r;
}

/* Etc.systmpdir: the system's temporary directory as CRuby answers it.
   The caller expands it, which turns '\' into '/' and drops the trailing
   separator both of the native answers leave. */
const char *sp_Dir_systmpdir(void) {
  char u[PATH_MAX];
  int n = 0;
#if defined(_WIN32)
  /* GetTempPathW, in UTF-8. "/tmp" is a path only Spinel's own file layer
     maps; a native program handed it cannot open it. */
  wchar_t w[MAX_PATH + 1];
  DWORD wn = GetTempPathW(MAX_PATH + 1, w);
  if (wn > 0 && wn <= MAX_PATH)
    n = WideCharToMultiByte(CP_UTF8, 0, w, (int)wn, u, (int)sizeof(u) - 1, NULL, NULL);
#elif defined(__APPLE__) && defined(_CS_DARWIN_USER_TEMP_DIR)
  /* the per-user directory under /var/folders, which $TMPDIR names */
  size_t cn = confstr(_CS_DARWIN_USER_TEMP_DIR, u, sizeof(u));
  if (cn > 1 && cn <= sizeof(u)) n = (int)cn - 1;   /* confstr counts the NUL */
#endif
  if (n <= 0) { memcpy(u, "/tmp", 4); n = 4; }
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, u, n);
  r[n] = '\0';
  sp_str_set_len(r, n);
  return r;
}
