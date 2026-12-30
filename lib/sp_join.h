#ifndef SP_JOIN_H
#define SP_JOIN_H
#include "sp_str.h"
#include "sp_string.h"

/* The first outer String supplies its encoding even when empty. A nested
   Array appends to the outer buffer, initially US-ASCII. Once a high byte
   is present only that encoding can supply more high bytes. */
typedef struct { int mode, high; } sp_JoinEncoding;

static inline const char *sp_join_encoding_name(int mode) {
  return mode == SP_STR_US_ASCII ? "US-ASCII" : mode == SP_STR_BINARY ? "BINARY (ASCII-8BIT)" : "UTF-8";
}
static inline void sp_join_part(sp_JoinEncoding *enc, const char *s, size_t len) {
  int mode = sp_str_encoding_mode_of(s);
  if (enc->mode < 0) enc->mode = mode;
  if (!len || (enc->high && enc->mode == mode) || sp_str_is_ascii7(s) || sp_bytes_all_ascii(s, len)) return;
  if (enc->high)
    sp_raise_cls("Encoding::CompatibilityError", sp_sprintf("incompatible character encodings: %s and %s",
                 sp_join_encoding_name(enc->mode), sp_join_encoding_name(mode)));
  enc->mode = mode;
  enc->high = 1;
}
static inline const char *sp_join_result(const char *s, sp_JoinEncoding enc) {
  if (!enc.high) sp_str_mark_ascii7(s);
  return sp_str_apply_encoding(s, enc.mode < 0 ? SP_STR_US_ASCII : enc.mode);
}
/* Numeric elements contribute ASCII bytes. Only a separator actually
   written between two elements can change the encoding. */
static inline const char *sp_join_numbers(const char *s, sp_int n, const char *sep) {
  sp_JoinEncoding enc = {SP_STR_US_ASCII, 0};
  if (n > 1 && sep) sp_join_part(&enc, sep, sp_str_byte_len(sep));
  return sp_join_result(s, enc);
}
#endif
