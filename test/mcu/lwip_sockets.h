/* lwIP's sockets, for tools/mcu_defines_check.sh: they have cmsghdr, and no SCM_RIGHTS. */
#include <sys/socket.h>
#undef SCM_RIGHTS
