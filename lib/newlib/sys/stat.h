#ifndef SP_NEWLIB_SYS_STAT_H
#define SP_NEWLIB_SYS_STAT_H
#include_next <sys/stat.h>
_BEGIN_STD_C
int lstat(const char *, struct stat *);
_END_STD_C
#endif
