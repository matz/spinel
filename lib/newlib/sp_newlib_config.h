#ifndef SP_NEWLIB_CONFIG_H
#define SP_NEWLIB_CONFIG_H
#ifndef SP_NO_SIGNALS
#define SP_NO_SIGNALS 1
#endif
#ifndef SP_NO_ALLOC_REPORT
#define SP_NO_ALLOC_REPORT 1
#endif
#ifndef SP_GC_STACK_MAX
#define SP_GC_STACK_MAX 256
#endif
#ifndef SP_GC_REMEMBERED_MAX
#define SP_GC_REMEMBERED_MAX 256
#endif
#ifndef SP_GC_PINNED_MAX
#define SP_GC_PINNED_MAX 128
#endif
#ifndef SP_GC_THRESHOLD_INIT
#define SP_GC_THRESHOLD_INIT (16 * 1024)
#endif
#ifndef SP_GC_MARK_STACK_MAX
#define SP_GC_MARK_STACK_MAX 1024
#endif
#ifndef SP_MAX_WORKERS
#define SP_MAX_WORKERS 1
#endif
#ifndef SP_EXC_STACK_MAX
#define SP_EXC_STACK_MAX 16
#endif
#ifndef SP_CATCH_STACK_MAX
#define SP_CATCH_STACK_MAX 16
#endif
#ifndef SP_FIBER_STACK_CACHE
#define SP_FIBER_STACK_CACHE 1
#endif
#ifndef SP_FIBER_STACK_CACHE_MAX
#define SP_FIBER_STACK_CACHE_MAX 1
#endif
#ifndef SP_POOL_DEFAULT_MAX
#define SP_POOL_DEFAULT_MAX 64
#endif
#ifndef SP_POLYARR_POOL_MAX
#define SP_POLYARR_POOL_MAX 64
#endif
#ifndef SP_DYN_SYMS_MAX
#define SP_DYN_SYMS_MAX 64
#endif
#ifndef SP_IO_RBUF_MIN
#define SP_IO_RBUF_MIN 4096
#endif
#ifndef SP_STR_CHAR_CACHE
#define SP_STR_CHAR_CACHE 0
#endif
#endif
