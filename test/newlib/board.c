/* What a board supplies beside the C library: picolibc's semihosting has no
   stat and no fcntl, which newlib's reaches through its own syscalls. */
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef __PICOLIBC__
int stat(const char *path, struct stat *st) {
  (void)path;
  (void)st;
  errno = ENOSYS;
  return -1;
}
int fcntl(int fd, int cmd, ...) {
  (void)fd;
  (void)cmd;
  errno = ENOSYS;
  return -1;
}
#endif
