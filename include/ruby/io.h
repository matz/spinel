#ifndef SPINEL_RUBY_IO_H
#define SPINEL_RUBY_IO_H
#include <ruby.h>
#include <sys/time.h>
#ifdef _WIN32
/* MinGW has no <poll.h>, and an extension compiles without lib/win32's.
   These are the POLLIN, POLLPRI and POLLOUT of lib/win32/poll.h, which
   the runtime waits with. */
#define RB_WAITFD_IN 0x0300
#define RB_WAITFD_PRI 0x0400
#define RB_WAITFD_OUT 0x0010
#else
#include <poll.h>
#define RB_WAITFD_IN POLLIN
#define RB_WAITFD_PRI POLLPRI
#define RB_WAITFD_OUT POLLOUT
#endif
enum {
    RUBY_IO_READABLE = RB_WAITFD_IN,
    RUBY_IO_WRITABLE = RB_WAITFD_OUT,
    RUBY_IO_PRIORITY = RB_WAITFD_PRI
};
/* Deliberately contains no CRuby FILE*, buffers, or encoding state. */
typedef struct { int fd; int mode; } rb_io_t;
void rb_io_check_initialized(rb_io_t *);
void rb_io_check_closed(rb_io_t *);
#define FPTR_TO_FD(fptr) ((fptr)->fd)
VALUE rb_io_path(VALUE);
VALUE rb_io_taint_check(VALUE);
void rb_io_set_nonblock(rb_io_t *);
#endif
