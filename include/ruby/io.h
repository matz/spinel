#ifndef SPINEL_RUBY_IO_H
#define SPINEL_RUBY_IO_H
#include <ruby.h>
/* Deliberately contains no CRuby FILE*, buffers, or encoding state. */
typedef struct { int fd; int mode; } rb_io_t;
void rb_io_check_initialized(rb_io_t *);
void rb_io_check_closed(rb_io_t *);
#define FPTR_TO_FD(fptr) ((fptr)->fd)
VALUE rb_io_path(VALUE);
VALUE rb_io_taint_check(VALUE);
void rb_io_set_nonblock(rb_io_t *);
#endif
