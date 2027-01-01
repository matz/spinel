/* One entry of the user or the group database, in memory of the caller's own.

   getpwnam(3) and the others like it answer in one static buffer, which a
   lookup of another thread overwrites while the answer is read. These fill
   a buffer made for the call with the reentrant functions. A platform that
   has only the plain ones has no threads to race with either.

   Each answers the buffer the entry's strings are in, for the caller to
   free(3) once they are copied, or NULL where there is no such entry. */
#ifndef SP_USERDB_H
#define SP_USERDB_H
#include <errno.h>
#include <pwd.h>
#include <stdlib.h>
#if !defined(__wasi__) && !defined(__NEWLIB__)
#include <grp.h>
#endif
#include "sp_alloc.h"   /* sp_oom_die, SP_UNUSED */

#if defined(_WIN32) || defined(__wasi__) || defined(__NEWLIB__)
#define SP_USERDB_FIND(type, out, by_r, plain) \
  const struct type *e = (plain); \
  if (!e) return NULL; \
  char *buf = (char *)malloc(1); \
  if (!buf) sp_oom_die(); \
  *(out) = *e; \
  return buf
#else
/* ERANGE says the entry needs a larger buffer (a group of many members) */
#define SP_USERDB_FIND(type, out, by_r, plain) \
  for (size_t cap = 1024; ; cap *= 2) { \
    char *buf = (char *)malloc(cap); \
    struct type *e = NULL; \
    int err; \
    if (!buf) sp_oom_die(); \
    do err = (by_r); while (err == EINTR); \
    if (!err && e) return buf; \
    free(buf); \
    if (err != ERANGE) return NULL; \
  }
#endif

SP_UNUSED static char *sp_userdb_user(const char *name, struct passwd *pw) {
  SP_USERDB_FIND(passwd, pw, getpwnam_r(name, pw, buf, cap, &e), getpwnam(name));
}
SP_UNUSED static char *sp_userdb_uid(uid_t uid, struct passwd *pw) {
  SP_USERDB_FIND(passwd, pw, getpwuid_r(uid, pw, buf, cap, &e), getpwuid(uid));
}
#if !defined(__wasi__) && !defined(__NEWLIB__)
SP_UNUSED static char *sp_userdb_group(const char *name, struct group *gr) {
  SP_USERDB_FIND(group, gr, getgrnam_r(name, gr, buf, cap, &e), getgrnam(name));
}
SP_UNUSED static char *sp_userdb_gid(gid_t gid, struct group *gr) {
  SP_USERDB_FIND(group, gr, getgrgid_r(gid, gr, buf, cap, &e), getgrgid(gid));
}
#endif
#undef SP_USERDB_FIND
#endif
