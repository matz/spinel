#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <pwd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <dirent.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/termios.h>
#include <netdb.h>

#define SP_NEWLIB_WEAK __attribute__((weak))
#define SP_NEWLIB_NOSYS { errno = ENOSYS; return -1; }

SP_NEWLIB_WEAK int execvp(const char *f, char *const a[]) { (void)f; (void)a; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int execl(const char *p, const char *a, ...) { (void)p; (void)a; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK pid_t waitpid(pid_t p, int *st, int fl) { (void)p; (void)st; (void)fl; errno = ECHILD; return -1; }
SP_NEWLIB_WEAK FILE *popen(const char *c, const char *m) { (void)c; (void)m; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK int pclose(FILE *f) { (void)f; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int setpgid(pid_t p, pid_t g) { (void)p; (void)g; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK pid_t getpgid(pid_t p) { (void)p; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK pid_t getpgrp(void) { return 0; }
SP_NEWLIB_WEAK pid_t tcgetpgrp(int fd) { (void)fd; errno = ENOTTY; return -1; }
SP_NEWLIB_WEAK pid_t setsid(void) SP_NEWLIB_NOSYS
SP_NEWLIB_WEAK int pause(void) SP_NEWLIB_NOSYS
SP_NEWLIB_WEAK int getpriority(int w, id_t who) { (void)w; (void)who; return 0; }
SP_NEWLIB_WEAK int getrlimit(int r, struct rlimit *l) { (void)r; (void)l; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int setrlimit(int r, const struct rlimit *l) { (void)r; (void)l; SP_NEWLIB_NOSYS }

SP_NEWLIB_WEAK long sysconf(int n) { (void)n; SP_NEWLIB_NOSYS }

SP_NEWLIB_WEAK void (*signal(int s, void (*h)(int)))(int) { (void)s; (void)h; errno = ENOSYS; return SIG_ERR; }
SP_NEWLIB_WEAK int sigaction(int s, const struct sigaction *a, struct sigaction *o) { (void)s; (void)a; (void)o; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int sigprocmask(int h, const sigset_t *s, sigset_t *o) { (void)h; (void)s; (void)o; return 0; }

SP_NEWLIB_WEAK uid_t getuid(void) { return 0; }
SP_NEWLIB_WEAK uid_t geteuid(void) { return 0; }
SP_NEWLIB_WEAK gid_t getgid(void) { return 0; }
SP_NEWLIB_WEAK gid_t getegid(void) { return 0; }
SP_NEWLIB_WEAK int getgroups(int n, gid_t *g) { (void)n; (void)g; return 0; }
SP_NEWLIB_WEAK struct passwd *getpwnam(const char *n) { (void)n; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK char *crypt(const char *k, const char *s) { (void)k; (void)s; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK int gethostname(char *b, size_t n) { (void)b; (void)n; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int socketpair(int d, int t, int p, int sv[2]) { (void)d; (void)t; (void)p; (void)sv; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK const char *gai_strerror(int e) { (void)e; return "name resolution failed"; }
SP_NEWLIB_WEAK void cfmakeraw(struct termios *t) {
  t->c_iflag &= ~(tcflag_t)(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
  t->c_oflag &= ~(tcflag_t)OPOST;
  t->c_lflag &= ~(tcflag_t)(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
  t->c_cflag &= ~(tcflag_t)(CSIZE | PARENB);
  t->c_cflag |= CS8;
  t->c_cc[VMIN] = 1;
  t->c_cc[VTIME] = 0;
}

SP_NEWLIB_WEAK int pipe(int fd[2]) { (void)fd; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int dup(int fd) { (void)fd; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int dup2(int fd, int to) { (void)fd; (void)to; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int fsync(int fd) { (void)fd; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int flock(int fd, int op) { (void)fd; (void)op; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int ftruncate(int fd, off_t n) { (void)fd; (void)n; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int truncate(const char *p, off_t n) { (void)p; (void)n; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK ssize_t pread(int fd, void *b, size_t n, off_t o) { (void)fd; (void)b; (void)n; (void)o; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK ssize_t pwrite(int fd, const void *b, size_t n, off_t o) { (void)fd; (void)b; (void)n; (void)o; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *t) { (void)n; (void)r; (void)w; (void)e; (void)t; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK void flockfile(FILE *f) { (void)f; }
SP_NEWLIB_WEAK void funlockfile(FILE *f) { (void)f; }

SP_NEWLIB_WEAK char *getcwd(char *b, size_t n) { (void)b; (void)n; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK int chdir(const char *p) { (void)p; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int fchdir(int fd) { (void)fd; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int mkdir(const char *p, mode_t m) { (void)p; (void)m; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int rmdir(const char *p) { (void)p; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int mkfifo(const char *p, mode_t m) { (void)p; (void)m; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int chmod(const char *p, mode_t m) { (void)p; (void)m; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int fchmod(int fd, mode_t m) { (void)fd; (void)m; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int chown(const char *p, uid_t u, gid_t g) { (void)p; (void)u; (void)g; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int fchown(int fd, uid_t u, gid_t g) { (void)fd; (void)u; (void)g; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int faccessat(int d, const char *p, int m, int fl) { (void)d; (void)p; (void)m; (void)fl; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int utimensat(int d, const char *p, const struct timespec t[2], int fl) { (void)d; (void)p; (void)t; (void)fl; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK ssize_t readlink(const char *p, char *b, size_t n) { (void)p; (void)b; (void)n; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int symlink(const char *t, const char *p) { (void)t; (void)p; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK char *realpath(const char *p, char *r) { (void)p; (void)r; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK mode_t umask(mode_t m) { (void)m; return 022; }
SP_NEWLIB_WEAK int access(const char *p, int m) { (void)p; (void)m; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK int lstat(const char *p, struct stat *st) { return stat(p, st); }
SP_NEWLIB_WEAK ssize_t getline(char **b, size_t *n, FILE *fp) { return __getline(b, n, fp); }
SP_NEWLIB_WEAK ssize_t getdelim(char **b, size_t *n, int d, FILE *fp) { return __getdelim(b, n, d, fp); }

SP_NEWLIB_WEAK DIR *opendir(const char *p) { (void)p; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK DIR *fdopendir(int fd) { (void)fd; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK struct dirent *readdir(DIR *d) { (void)d; errno = ENOSYS; return NULL; }
SP_NEWLIB_WEAK int closedir(DIR *d) { (void)d; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK void rewinddir(DIR *d) { (void)d; }
SP_NEWLIB_WEAK long telldir(DIR *d) { (void)d; SP_NEWLIB_NOSYS }
SP_NEWLIB_WEAK void seekdir(DIR *d, long l) { (void)d; (void)l; }
SP_NEWLIB_WEAK int dirfd(DIR *d) { (void)d; SP_NEWLIB_NOSYS }

SP_NEWLIB_WEAK int clock_gettime(clockid_t id, struct timespec *ts) {
  struct timeval tv;
  (void)id;
  if (gettimeofday(&tv, NULL) != 0) return -1;
  ts->tv_sec = tv.tv_sec;
  ts->tv_nsec = (long)tv.tv_usec * 1000;
  return 0;
}
SP_NEWLIB_WEAK int clock_getres(clockid_t id, struct timespec *ts) {
  (void)id;
  if (ts) { ts->tv_sec = 0; ts->tv_nsec = 1000; }
  return 0;
}
SP_NEWLIB_WEAK int nanosleep(const struct timespec *req, struct timespec *rem) {
  struct timeval t0, t;
  long long want = (long long)req->tv_sec * 1000000 + req->tv_nsec / 1000;
  if (gettimeofday(&t0, NULL) != 0) return -1;
  do {
    if (gettimeofday(&t, NULL) != 0) return -1;
  } while ((long long)(t.tv_sec - t0.tv_sec) * 1000000 + (t.tv_usec - t0.tv_usec) < want);
  if (rem) { rem->tv_sec = 0; rem->tv_nsec = 0; }
  return 0;
}
