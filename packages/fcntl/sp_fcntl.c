/* sp_fcntl.c -- the constants of the `fcntl` spin package (Path B carried
   C), linked on demand when `require "fcntl"` appears.

   CRuby's ext/fcntl defines each Fcntl constant the platform's <fcntl.h>
   has, with its value there. The Ruby of the package reads each one once
   as it loads; a name the platform lacks answers SP_FCNTL_NONE, and the
   package leaves that constant undefined, as CRuby does. */
/* (glibc names F_GETPIPE_SZ / F_SETPIPE_SZ, which CRuby defines on Linux,
   under _GNU_SOURCE only) */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include "spinel/runtime.h"
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#endif

#define SP_FCNTL_NONE (-1)

sp_int sp_fcntl_const(const char *name) {
  static const struct { const char *name; long value; } k[] = {
#ifdef F_DUPFD
    { "F_DUPFD", F_DUPFD },
#endif
#ifdef F_GETFD
    { "F_GETFD", F_GETFD },
#endif
#ifdef F_GETLK
    { "F_GETLK", F_GETLK },
#endif
#ifdef F_SETFD
    { "F_SETFD", F_SETFD },
#endif
#ifdef F_GETFL
    { "F_GETFL", F_GETFL },
#endif
#ifdef F_SETFL
    { "F_SETFL", F_SETFL },
#endif
#ifdef F_SETLK
    { "F_SETLK", F_SETLK },
#endif
#ifdef F_SETLKW
    { "F_SETLKW", F_SETLKW },
#endif
#ifdef FD_CLOEXEC
    { "FD_CLOEXEC", FD_CLOEXEC },
#endif
#ifdef F_RDLCK
    { "F_RDLCK", F_RDLCK },
#endif
#ifdef F_UNLCK
    { "F_UNLCK", F_UNLCK },
#endif
#ifdef F_WRLCK
    { "F_WRLCK", F_WRLCK },
#endif
#ifdef F_DUP2FD
    { "F_DUP2FD", F_DUP2FD },
#endif
#ifdef F_PREALLOCATE
    { "F_PREALLOCATE", F_PREALLOCATE },
#endif
#ifdef F_GETPIPE_SZ
    { "F_GETPIPE_SZ", F_GETPIPE_SZ },
#endif
#ifdef F_SETPIPE_SZ
    { "F_SETPIPE_SZ", F_SETPIPE_SZ },
#endif
#ifdef O_CREAT
    { "O_CREAT", O_CREAT },
#endif
#ifdef O_EXCL
    { "O_EXCL", O_EXCL },
#endif
#ifdef O_NOCTTY
    { "O_NOCTTY", O_NOCTTY },
#endif
#ifdef O_TRUNC
    { "O_TRUNC", O_TRUNC },
#endif
#ifdef O_APPEND
    { "O_APPEND", O_APPEND },
#endif
#ifdef O_NONBLOCK
    { "O_NONBLOCK", O_NONBLOCK },
#endif
#ifdef O_NDELAY
    { "O_NDELAY", O_NDELAY },
#endif
#ifdef O_RDONLY
    { "O_RDONLY", O_RDONLY },
#endif
#ifdef O_RDWR
    { "O_RDWR", O_RDWR },
#endif
#ifdef O_WRONLY
    { "O_WRONLY", O_WRONLY },
#endif
#ifdef O_ACCMODE
    { "O_ACCMODE", O_ACCMODE },
#endif
  };
  for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
    if (!strcmp(k[i].name, name)) return (sp_int)k[i].value;
  return SP_FCNTL_NONE;
}
