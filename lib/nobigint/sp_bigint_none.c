/* lib/nobigint/sp_bigint_none.c: the bigint runtime's entry points for a program
   built with --no-bigint, linked ahead of libspinel_rt.a in place of
   sp_bigint.o (src/main.c). No value of such a program is a Bignum: a
   value that can only be one is refused at compile time, and an Integer
   operation past the word raises RangeError. The runtime's boxed paths
   (inspect, to_i, the numeric tower) still name these functions on their
   Bignum branches, and without this object they pulled the whole
   arbitrary-precision implementation into the link. Each one here raises
   instead; none can be reached by a value the program holds.

   They are defined without their parameters, and no header declares them
   here: none returns, so the calling convention a caller expects is never
   used. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noreturn))
#endif
void sp_raise_cls(const char *cls, const char *msg);

/* (make no-bigint-test reads the link: every sp_bigint_* function in the
   binary is one of these few-byte entries, none sp_bigint.o's code) */
void sp_bigint_abs_v(void);
void sp_bigint_abs_v(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_abs_v: no value of this program is a Bignum"); }
void sp_bigint_add(void);
void sp_bigint_add(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_add: no value of this program is a Bignum"); }
void sp_bigint_and(void);
void sp_bigint_and(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_and: no value of this program is a Bignum"); }
void sp_bigint_bit_length(void);
void sp_bigint_bit_length(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_bit_length: no value of this program is a Bignum"); }
void sp_bigint_byte_len(void);
void sp_bigint_byte_len(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_byte_len: no value of this program is a Bignum"); }
void sp_bigint_cmp(void);
void sp_bigint_cmp(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_cmp: no value of this program is a Bignum"); }
void sp_bigint_digits_buf(void);
void sp_bigint_digits_buf(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_digits_buf: no value of this program is a Bignum"); }
void sp_bigint_div(void);
void sp_bigint_div(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_div: no value of this program is a Bignum"); }
void sp_bigint_even_p(void);
void sp_bigint_even_p(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_even_p: no value of this program is a Bignum"); }
void sp_bigint_free(void);
void sp_bigint_free(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_free: no value of this program is a Bignum"); }
void sp_bigint_from_le_bytes(void);
void sp_bigint_from_le_bytes(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_from_le_bytes: no value of this program is a Bignum"); }
void sp_bigint_gcd(void);
void sp_bigint_gcd(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_gcd: no value of this program is a Bignum"); }
void sp_bigint_int_size(void);
void sp_bigint_int_size(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_int_size: no value of this program is a Bignum"); }
void sp_bigint_isqrt(void);
void sp_bigint_isqrt(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_isqrt: no value of this program is a Bignum"); }
void sp_bigint_lcm(void);
void sp_bigint_lcm(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_lcm: no value of this program is a Bignum"); }
void sp_bigint_low_u64(void);
void sp_bigint_low_u64(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_low_u64: no value of this program is a Bignum"); }
void sp_bigint_mag_u64(void);
void sp_bigint_mag_u64(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_mag_u64: no value of this program is a Bignum"); }
void sp_bigint_mod(void);
void sp_bigint_mod(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_mod: no value of this program is a Bignum"); }
void sp_bigint_mul(void);
void sp_bigint_mul(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_mul: no value of this program is a Bignum"); }
void sp_bigint_new_double(void);
void sp_bigint_new_double(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_new_double: no value of this program is a Bignum"); }
void sp_bigint_new_int(void);
void sp_bigint_new_int(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_new_int: no value of this program is a Bignum"); }
void sp_bigint_new_str(void);
void sp_bigint_new_str(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_new_str: no value of this program is a Bignum"); }
void sp_bigint_new_u64(void);
void sp_bigint_new_u64(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_new_u64: no value of this program is a Bignum"); }
void sp_bigint_not(void);
void sp_bigint_not(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_not: no value of this program is a Bignum"); }
void sp_bigint_or(void);
void sp_bigint_or(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_or: no value of this program is a Bignum"); }
void sp_bigint_pow(void);
void sp_bigint_pow(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_pow: no value of this program is a Bignum"); }
void sp_bigint_powmod(void);
void sp_bigint_powmod(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_powmod: no value of this program is a Bignum"); }
void sp_bigint_powmod_big(void);
void sp_bigint_powmod_big(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_powmod_big: no value of this program is a Bignum"); }
void sp_bigint_remainder(void);
void sp_bigint_remainder(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_remainder: no value of this program is a Bignum"); }
void sp_bigint_round_prec(void);
void sp_bigint_round_prec(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_round_prec: no value of this program is a Bignum"); }
void sp_bigint_shl(void);
void sp_bigint_shl(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_shl: no value of this program is a Bignum"); }
void sp_bigint_shr(void);
void sp_bigint_shr(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_shr: no value of this program is a Bignum"); }
void sp_bigint_sign(void);
void sp_bigint_sign(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_sign: no value of this program is a Bignum"); }
void sp_bigint_sub(void);
void sp_bigint_sub(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_sub: no value of this program is a Bignum"); }
void sp_bigint_to_double(void);
void sp_bigint_to_double(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_to_double: no value of this program is a Bignum"); }
void sp_bigint_to_int(void);
void sp_bigint_to_int(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_to_int: no value of this program is a Bignum"); }
void sp_bigint_to_le_bytes(void);
void sp_bigint_to_le_bytes(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_to_le_bytes: no value of this program is a Bignum"); }
void sp_bigint_to_s(void);
void sp_bigint_to_s(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_to_s: no value of this program is a Bignum"); }
void sp_bigint_to_s_base(void);
void sp_bigint_to_s_base(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_to_s_base: no value of this program is a Bignum"); }
void sp_bigint_xor(void);
void sp_bigint_xor(void) { sp_raise_cls("RangeError", "--no-bigint: sp_bigint_xor: no value of this program is a Bignum"); }
