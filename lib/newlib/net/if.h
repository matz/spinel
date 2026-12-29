#ifndef SP_NEWLIB_NET_IF_H
#define SP_NEWLIB_NET_IF_H
#if __has_include_next(<net/if.h>)
#include_next <net/if.h>
#endif
#include <sys/cdefs.h>
#ifndef IF_NAMESIZE
#define IF_NAMESIZE 16
#endif
/* libnx has the constants and leaves out the functions */
_BEGIN_STD_C
char *if_indextoname(unsigned int, char *);
unsigned int if_nametoindex(const char *);
_END_STD_C
#endif
