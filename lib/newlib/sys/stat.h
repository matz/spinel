#ifndef SP_NEWLIB_SYS_STAT_H
#define SP_NEWLIB_SYS_STAT_H
#include_next <sys/stat.h>
_BEGIN_STD_C
static inline int lstat(const char *p, struct stat *st) { return stat(p, st); }   /* no symbolic links */
_END_STD_C
#endif
