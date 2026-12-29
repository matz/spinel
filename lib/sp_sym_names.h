/* sp_sym_names.h -- which names Symbol#inspect shows bare. The runtime
   (lib/sp_str_cold.c) and the compiler, for the messages it writes out
   (src/codegen_util.c), both read the rule here, so a name inspects the same
   from either. The text is NUL-terminated; a name holding a NUL, or bytes
   that are no UTF-8, is the caller's to quote. */
#ifndef SP_SYM_NAMES_H
#define SP_SYM_NAMES_H
#include <string.h>

/* Identifier classification, locale-independent on purpose (no LC_CTYPE):
   ASCII letters/digits/underscore by table, and any byte >= 0x80 counts as
   an identifier character -- CRuby treats non-ASCII codepoints as valid
   unquoted symbol characters (`:café` inspects without quotes). */
static inline int sp_ident_continue(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_' || c >= 0x80;
}
/* An identifier, with `suffix` one trailing `?`, `!` or `=` too */
static inline int sp_sym_ident_text_p(const char *p, int suffix) {
  unsigned char c = (unsigned char)*p;
  if (!sp_ident_continue(c) || (c >= '0' && c <= '9')) return 0;
  while (sp_ident_continue((unsigned char)*p)) p++;
  if (suffix && (*p == '?' || *p == '!' || *p == '=')) p++;
  return *p == '\0';
}
/* A symbol prints without quotes when its name is a plain identifier (an
   @ivar / @@cvar / $gvar, or a bare name optionally ending in ? ! =) or a
   known operator method name; otherwise it is quoted like a string: :"a b". */
static inline int sp_sym_simple_text_p(const char *n) {
  if (*n == '$') {
    /* the special globals print bare too, as CRuby's symbol name rule reads
       them: one punctuation byte ($! $~ $0 ...), $- and one identifier
       character ($-w), and the numbered match groups ($1 $12) */
    const char *g = n + 1;
    if (g[0] && !g[1] && strchr("~*$?!@/\\;,.=:<>\"&`'+0", g[0])) return 1;
    if (g[0] == '-' && g[1] && !g[2]) return sp_ident_continue((unsigned char)g[1]);
    if (g[0] >= '1' && g[0] <= '9') return g[strspn(g, "0123456789")] == '\0';
    return sp_sym_ident_text_p(g, 0);
  }
  if (*n == '@') return sp_sym_ident_text_p(n + (n[1] == '@' ? 2 : 1), 0);
  if (sp_sym_ident_text_p(n, 1)) return 1;
  static const char *const ops[] = {
    "+", "-", "*", "/", "%", "**", "==", "===", "!=", "=~", "!~",
    "<", "<=", ">", ">=", "<=>", "<<", ">>", "&", "|", "^", "~",
    "!", "+@", "-@", "[]", "[]=", "`", NULL };
  for (int i = 0; ops[i]; i++) if (!strcmp(n, ops[i])) return 1;
  return 0;
}
#endif
