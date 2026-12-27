#ifndef SP_EXECINFO_H
#define SP_EXECINFO_H
/* sp_execinfo.h -- <execinfo.h> where backtrace(3) can be called, and
 * HAVE_EXECINFO_H to say so. Not every libc ships the header, and the NDK's
 * is there at every API level but declares nothing below 33. Below that,
 * Termux has a library of its own (src/main.c links it): its header is a copy
 * of the NDK's with no macro to tell the two apart, so its fixed path does. */
#if defined(__ANDROID__) && __ANDROID_API__ < 33
#  if __has_include("/data/data/com.termux/files/usr/include/execinfo.h")
#    include "/data/data/com.termux/files/usr/include/execinfo.h"
#    define HAVE_EXECINFO_H 1
#  endif
#elif defined(__has_include)
#  if __has_include(<execinfo.h>)
#    include <execinfo.h>
#    define HAVE_EXECINFO_H 1
#  endif
#elif defined(__GLIBC__) || defined(__APPLE__) || defined(__FreeBSD__)
#  include <execinfo.h>
#  define HAVE_EXECINFO_H 1
#endif
#endif
