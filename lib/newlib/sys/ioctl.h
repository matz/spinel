#ifndef SP_NEWLIB_SYS_IOCTL_H
#define SP_NEWLIB_SYS_IOCTL_H
#if __has_include_next(<sys/ioctl.h>)
#include_next <sys/ioctl.h>
#else
#include <errno.h>
static inline int ioctl(int fd, unsigned long req, ...) { (void)fd; (void)req; errno = ENOTTY; return -1; }
#endif
#ifndef TIOCGWINSZ
#define TIOCGWINSZ 0x5413
#define TIOCSWINSZ 0x5414
struct winsize { unsigned short ws_row, ws_col, ws_xpixel, ws_ypixel; };
#endif
#endif
