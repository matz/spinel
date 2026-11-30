#ifndef SPINEL_RUBY_UTIL_H
#define SPINEL_RUBY_UTIL_H
#include <ruby.h>
char *ruby_strdup(const char *);
/* Not libc's strdup: CRuby's ruby/util.h redirects it, so an extension xfree's the copy. */
#undef strdup
#define strdup(s) ruby_strdup(s)
#endif
