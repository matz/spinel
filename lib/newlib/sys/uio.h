#ifndef SP_NEWLIB_SYS_UIO_H
#define SP_NEWLIB_SYS_UIO_H
#if __has_include_next(<sys/uio.h>)
#include_next <sys/uio.h>
#else
#include <sys/socket.h>   /* struct iovec: lwIP's is there, as the one for no network */
#endif
#endif
