#ifndef SP_NEWLIB_SYS_DIRENT_H
#define SP_NEWLIB_SYS_DIRENT_H
#ifndef SP_NO_DIRENT
#include_next <sys/dirent.h>
#else
#include <sys/types.h>
#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8
#define DT_LNK     10
struct dirent {
  ino_t d_ino;
  unsigned char d_type;
  char d_name[256];
};
typedef struct sp_newlib_dir DIR;
_BEGIN_STD_C
DIR *opendir(const char *);
DIR *fdopendir(int);
struct dirent *readdir(DIR *);
int closedir(DIR *);
void rewinddir(DIR *);
long telldir(DIR *);
void seekdir(DIR *, long);
int dirfd(DIR *);
_END_STD_C
#endif
#endif
