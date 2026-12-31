/* lib/sp_format_polyarr.inc -- the body of String#% over an Array of
   arguments, compiled twice: as sp_str_format_polyarr in lib/sp_poly_cold.c,
   and as sp_str_format_polyarr_nf, without the float conversions, in
   lib/sp_format_nf.c (SP_FMT_NO_FLOAT). */
/* The digits at *pp into *n: NULL, or the words of CRuby's ArgumentError, for a count past an int and for a format
   that ends at the digits. */
static const char *sp_fmt_digits(const char **pp, const char *pend, int prec, int star, long long *n) {
  const char *p = *pp;
  *n = 0;
  for (; p < pend && *p >= '0' && *p <= '9'; p++) {
    *n = *n * 10 + (*p - '0');
    if (*n > INT32_MAX) return !prec ? "width too big" : star ? "prec too big" : "precision too big";
  }
  *pp = p;
  return p >= pend ? "malformed format string - %*[0-9]" : NULL;
}
/* Encoding propagation for sprintf / String#%: the output begins with fmt's
   encoding; an ASCII-only argument leaves it unchanged, a non-ASCII argument
   in the other encoding adopts that encoding when the output so far is ASCII
   only and raises Encoding::CompatibilityError otherwise. */
static inline void sp_fmt_enc_step(int *enc, int *acc_non_ascii, const char *part, size_t len) {
  if (!len || sp_str_is_ascii7(part) || sp_bytes_all_ascii(part, len)) return;
  int mode = sp_str_encoding_mode_of(part);
  if (mode != *enc) {
    if (*acc_non_ascii) {
      static const char *const names[] = { "UTF-8", "BINARY (ASCII-8BIT)", "US-ASCII" };
      sp_raise_cls("Encoding::CompatibilityError",
                   sp_sprintf("incompatible character encodings: %s and %s", names[*enc], names[mode]));
    }
    *enc = mode;
  }
  *acc_non_ascii = 1;
}
SP_FMT_LINKAGE const char *SP_FMT_FN(const char *fmt, sp_PolyArray *a) {
  /* a %p or %s formats by inspect / to_s, which allocate: a list the call
     made for this (an Array of Floats boxed for it) was freed partway */
  SP_GC_ROOT_STR(fmt); SP_GC_ROOT(a);
  /* the format's bytes, a NUL among them: CRuby copies one like any other
     byte, where reading it as a C string ended the format there */
  size_t flen = sp_str_byte_len(fmt);
  const char *pend = fmt + flen;
  char sb[512];
  char *buf = sb;
  size_t cap = sizeof(sb);
  size_t out = 0; const char *p = fmt;
  /* past sb the output is a String the GC holds: a raise from here, or from a method an argument's conversion runs,
     leaves nothing to free */
  const char *held = NULL; SP_GC_ROOT_STR(held);
#define SP_FMT_ENSURE(need) do { \
    size_t _need = (size_t)(need); \
    if (_need >= cap - out) { \
      if (_need > SIZE_MAX - out - 1) { perror("malloc"); exit(1); } \
      size_t _min = out + _need + 1; \
      /* (the first String is about as long as the result, which it then can be; one outgrown doubles) */ \
      size_t _more = held ? _min : (size_t)(pend - p) + 32; \
      size_t _nc = _min < SIZE_MAX - _more ? _min + _more : _min; \
      char *_nb = sp_str_alloc_nogc(_nc - 1);   /* (the text to copy may be held by nothing else) */ \
      if (out) memcpy(_nb, buf, out); \
      held = buf = _nb; cap = _nc; \
    } \
  } while (0)
  int enc = sp_str_encoding_mode_of(fmt);
  int acc_non_ascii = 0;
  int fmt_a7 = sp_str_is_ascii7(fmt);
  /* CRuby refuses to mix numbered (%1$s), sequential (%s) and named (%<a>d)
     references in one format string (#3723): `used` is the last sequential
     argument taken, -1 after a numbered one and -2 after a named one, and
     `next` the next sequential one. Both count from 1. */
  sp_int used = 0, next = 1;
#define SP_FMT_FAIL(msg) do { sp_raise_cls("ArgumentError", (msg)); } while (0)
#define SP_FMT_NEXT_ARG(dst) do { \
    if (used < 0) SP_FMT_FAIL(sp_sprintf("unnumbered(%lld) mixed with %s", (long long)next, used == -1 ? "numbered" : "named")); \
    used = next++; \
    if (used > a->len) SP_FMT_FAIL("too few arguments"); \
    dst = a->data[used - 1]; \
  } while (0)
#define SP_FMT_NTH_ARG(dst, n) do { \
    if (used > 0) SP_FMT_FAIL(sp_sprintf("numbered(%lld) after unnumbered(%lld)", (long long)(n), (long long)used)); \
    if (used == -2) SP_FMT_FAIL(sp_sprintf("numbered(%lld) after named", (long long)(n))); \
    if ((n) < 1) SP_FMT_FAIL(sp_sprintf("invalid index - %lld$", (long long)(n))); \
    used = -1; \
    if ((n) > a->len) SP_FMT_FAIL("too few arguments"); \
    dst = a->data[(n) - 1]; \
  } while (0)
  sp_RbVal v = sp_box_nil(); SP_GC_ROOT_RBVAL(v);
  while (p < pend) {
    if (*p != '%') {
      const char *pct = (const char *)memchr(p, '%', (size_t)(pend - p));
      size_t run = pct ? (size_t)(pct - p) : (size_t)(pend - p);
      if (!acc_non_ascii && !fmt_a7 && !sp_bytes_all_ascii(p, run)) acc_non_ascii = 1;
      SP_FMT_ENSURE(run);
      memcpy(buf + out, p, run);
      out += run; p += run; continue;
    }
    if (p + 1 < pend && p[1] == '%') {
      SP_FMT_ENSURE(1);
      buf[out++] = '%'; p += 2; continue;
    }
    /* Fast path for bare sequential %s: skip spec parsing, fmt_use copy, and
       sp_str_length completely. */
    if (p + 1 < pend && p[1] == 's' && used >= 0 && next <= a->len) {
      p += 2;
      used = next++;
      v = a->data[used - 1];
      const char *sv = sp_rbval_string_bytes(v);
      if (!sv) {
        sv = sp_poly_to_s(v);
        if (!sv) sv = "";
      }
      size_t svl = sp_str_byte_len(sv);
      sp_fmt_enc_step(&enc, &acc_non_ascii, sv, svl);
      SP_FMT_ENSURE(svl);
      if (svl) memcpy(buf + out, sv, svl);
      out += svl;
      continue;
    }
    /* a trailing bare `%` is a malformed format, not a literal (#3723) */
    if (p + 1 == pend) SP_FMT_FAIL("incomplete format specifier; use %% (double %) instead");
    /* the flags, each once, the width and the precision, for the conversions below: 31 bytes at most */
    char spec[64]; size_t sl = 0; spec[sl++] = *p++;
    /* CRuby's sprintf takes the flags ahead of the width and the width ahead
       of the precision, each number once. `N$` and `<name>` give the value
       and may stand anywhere among them (`%-5<s>s`, `%*1$.*2$3$d`); `{name}`
       is the conversion itself, the value's to_s. */
    int have_width = 0, have_prec = 0, have_value = 0, plain = 1;
    const char *name = NULL; int name_len = 0;
    char conv = 0;
    const char *bad;
    while (!conv) {
      char c = p < pend ? *p : 0;
      /* (the usual end, ahead of the rest) */
      if (c == 'd' || c == 's' || c == 'f' || c == 'x') { conv = c; p++; break; }
      if (c == ' ' || c == '#' || c == '+' || c == '-' || c == '0') {
        if (have_width) SP_FMT_FAIL("flag after width");
        if (have_prec) SP_FMT_FAIL("flag after precision");
        if (!memchr(spec + 1, c, sl - 1)) spec[sl++] = c;
        plain = 0; p++;
      }
      else if ((c >= '1' && c <= '9') || c == '*' || c == '.') {
        int prec = c == '.', star = c == '*';
        long long n = 0;
        const char *digits = NULL;
        if (prec) {
          if (have_prec) SP_FMT_FAIL("precision given twice");
          have_prec = 1; plain = 0; p++;
          star = p < pend && *p == '*';
        }
        else if (star) {
          if (have_width) SP_FMT_FAIL("width given twice");
          if (have_prec) SP_FMT_FAIL("width after precision");
          have_width = 1; plain = 0;
        }
        if (star) {
          /* the next argument is the number, or with `*N$` the Nth */
          const char *q = ++p;
          sp_RbVal wv;
          if ((bad = sp_fmt_digits(&p, pend, prec, star, &n))) SP_FMT_FAIL(bad);
          if (*p == '$') { SP_FMT_NTH_ARG(wv, n); p++; }
          else { SP_FMT_NEXT_ARG(wv); p = q; }
          if (wv.tag == SP_TAG_FLT && !(wv.v.f >= (sp_float)INTPTR_MIN && wv.v.f < -(sp_float)INTPTR_MIN)) {
            sp_float_arg_check(wv.v.f);
          }
          if (wv.tag == SP_TAG_INT) n = (long long)wv.v.i;
          else if (wv.tag == SP_TAG_FLT) n = (long long)wv.v.f;
          /* anything else converts as NUM2INT does, through #to_int, and is
             CRuby's TypeError without one (nil, a String), not a width of 0 */
          else n = (long long)sp_poly_arg_int_chk(wv);
          /* a number past what a C int holds is CRuby's RangeError, not a size */
          if (n > INT32_MAX || n < INT32_MIN) {
            sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", n, n < 0 ? "small" : "big"));
          }
          /* a negative width left-justifies, and a negative precision is none */
          if (n < 0 && prec) continue;
          if (n == INT32_MIN) SP_FMT_FAIL("width too big");
        }
        else {
          digits = p;
          if ((bad = sp_fmt_digits(&p, pend, prec, star, &n))) SP_FMT_FAIL(bad);
          if (!prec && *p == '$') {
            if (have_value) SP_FMT_FAIL(sp_sprintf("value given twice - %lld$", n));
            SP_FMT_NTH_ARG(v, n);
            have_value = 1; p++;
            continue;
          }
          if (!prec) {
            if (have_width) SP_FMT_FAIL("width given twice");
            if (have_prec) SP_FMT_FAIL("width after precision");
            have_width = 1; plain = 0;
          }
        }
        if (prec) spec[sl++] = '.';
        /* (as written, unless that is many leading zeros) */
        if (digits && p - digits <= 10) { while (digits < p) spec[sl++] = *digits++; }
        else sl += (size_t)snprintf(spec + sl, 24, "%lld", n);
      }
      else if (c == '<' || c == '{') {
        char close = c == '<' ? '>' : '}';
        const char *e = (const char *)memchr(p, close, (size_t)(pend - p));
        if (!e) SP_FMT_FAIL("malformed name - unmatched parenthesis");
        int len = (int)(e - p) + 1;
        if (name) SP_FMT_FAIL(sp_sprintf("named%.*s after <%.*s>", len, p, name_len, name));
        if (used > 0) SP_FMT_FAIL(sp_sprintf("named%.*s after unnumbered(%lld)", len, p, (long long)used));
        if (used == -1) SP_FMT_FAIL(sp_sprintf("named%.*s after numbered", len, p));
        used = -2;
        name = p + 1; name_len = len - 2;
        const char *nm = sp_str_from_bytes(name, (size_t)name_len);
        SP_GC_ROOT_STR(nm);
        v = sp_fmt_named_ref(a, nm, close);
        have_value = 1;
        p = e + 1;
        if (c == '{') conv = 's';
      }
      /* (the bare `%%` is above; `%1$%` is one too) */
      else if (c == '%') {
        if (!plain) SP_FMT_FAIL("invalid format character - %");
        conv = '%'; p++;
      }
      else if (c && strchr("csdiuoxXbBpfgGeEaA", c)) { conv = c; p++; }
      else if (c > ' ' && c < 127) SP_FMT_FAIL(sp_sprintf("malformed format string - %%%c", c));
      else SP_FMT_FAIL("malformed format string");
    }
    if (conv == '%') { SP_FMT_ENSURE(1); buf[out++] = '%'; continue; }
    /* Ruby's %u is %d: it prints a negative as -N rather than wrapping */
    if (conv == 'u') conv = 'd';
    spec[sl++] = conv;
    /* CRuby raises rather than padding a missing argument with nil/0 */
    if (!have_value) SP_FMT_NEXT_ARG(v);
    char tmp[256]; int wn = 0;
    char *wide = NULL;   /* a field longer than tmp, formatted again into the heap */
    const char *text = sp_rbval_string_bytes(v);
    if (conv == 'd' || conv == 'i' || conv == 'x' || conv == 'X' || conv == 'o' ||
        conv == 'b' || conv == 'B') {
      long long lv = 0;
      /* a program object converts as Integer() does (its #to_int, then its
         #to_i), boxed: a Bignum answer takes the Bignum arm below. The
         conversion may allocate. */
      /* (and a Rational or a Complex truncates as Integer() does: format("%d", 3r/4) is "0") */
      if (sp_poly_is_user_obj(v) || sp_poly_is_rational(v) || sp_poly_is_brat(v) ||
          (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX)) {
        SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
        v = sp_kernel_Integer_val(v, 0, 1);
      }
      /* A BIGNUM does not fit the long long the conversions below format, and
         truncating it printed 0 for every value past 64 bits. Render its own
         digits in the requested base and lay them out as the binary
         formatter does (#4010). */
      if (v.tag == SP_TAG_BIGINT && v.v.p) {
        sp_int base = (conv == 'x' || conv == 'X') ? 16 : (conv == 'o') ? 8
                    : (conv == 'b' || conv == 'B') ? 2 : 10;
        const char *bs = sp_bigint_to_s_base((sp_Bigint *)v.v.p, base);
        if (!bs) bs = "0";
        /* a negative non-decimal one is shown as its two's complement, as
           an Integer's is */
        wn = sp_fmt_binary_big(spec, sl, conv, bs, tmp, sizeof(tmp));
        for (size_t wsz = sizeof(tmp) * 2; wn >= (int)(wsz / 2) && wsz <= ((size_t)1 << 30); wsz *= 2) {
          char *w2 = (char *)realloc(wide, wsz);
          if (!w2) { wn = (int)sizeof(tmp); free(wide); wide = NULL; break; }
          wide = w2;
          wn = sp_fmt_binary_big(spec, sl, conv, bs, wide, wsz);
        }
        if (wn < 0) {
          free(wide);
          sp_raise_cls("ArgumentError", wn == -2 ? "precision too big" : "width too big");
        }
      }
      else {
      if (v.tag == SP_TAG_FLT && !(v.v.f >= (sp_float)INTPTR_MIN && v.v.f < -(sp_float)INTPTR_MIN)) {
        (void)sp_float_to_i_checked(v.v.f);
      }
      if (v.tag == SP_TAG_INT) lv = (long long)v.v.i;
      else if (v.tag == SP_TAG_FLT) lv = (long long)v.v.f;
      /* a String argument converts the way Integer() does, so unparseable text
         is an ArgumentError rather than a silent zero (#3554) */
      else if (text) lv = (long long)sp_str_to_i_strict(text);
      /* a user object converts through its #to_int, then #to_str or #to_i, as Integer() does */
      else if (sp_poly_is_user_obj(v)) {
        SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
        lv = (long long)sp_poly_Integer_ex(v, 0, 1).v;
      }
      /* Anything else is not a number at all, and formatting it as 0 was a
         quiet wrong answer where CRuby refuses (#4010). Same wording and same
         value spelling as Integer() uses. */
      else { sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Integer", sp_convert_src_name(v))); }
      /* the non-decimal bases go through our own formatter: C's printf drops
         the '+' and ' ' flags on them and has no two's-complement form */
      if (conv == 'd' || conv == 'i') {
        int left = 0, plus = 0, space = 0, zero = 0, width = 0, prec = -1;
        size_t fi = 1;
        for (; fi + 1 < sl; fi++) {
          char fc = spec[fi];
          if (fc == '-') left = 1;
          else if (fc == '+') plus = 1;
          else if (fc == ' ') space = 1;
          else if (fc == '0') zero = 1;
          else if (fc == '#') {}
          else break;
        }
        int ok = 1;
        while (fi + 1 < sl && spec[fi] >= '0' && spec[fi] <= '9') {
          if (width > 100000) { ok = 0; break; }
          width = width * 10 + (spec[fi++] - '0');
        }
        if (ok && fi + 1 < sl && spec[fi] == '.') {
          fi++; prec = 0;
          while (fi + 1 < sl && spec[fi] >= '0' && spec[fi] <= '9') {
            if (prec > 100000) { ok = 0; break; }
            prec = prec * 10 + (spec[fi++] - '0');
          }
        }
        if (ok && fi + 1 == sl) {
          int neg = lv < 0;
          uint64_t uv = neg ? (uint64_t)(-(lv + 1)) + 1ULL : (uint64_t)lv;
          int nd = (uv == 0 && prec == 0) ? 0 : sp_u64_ndigits(uv);
          int zprec = prec > nd ? prec - nd : 0;
          char sign = neg ? '-' : plus ? '+' : space ? ' ' : 0;
          int slen = sign ? 1 : 0;
          int body = slen + zprec + nd;
          int pad = width > body ? width - body : 0;
          int total = body + pad;
          int zpad = (!left && zero && prec < 0) ? pad : 0;
          int spad = pad - zpad;
          SP_FMT_ENSURE((size_t)total);
          char *dst = buf + out;
          if (!left && spad) { memset(dst, ' ', (size_t)spad); dst += spad; }
          if (sign) *dst++ = sign;
          int zeros = zpad + zprec;
          if (zeros) { memset(dst, '0', (size_t)zeros); dst += zeros; }
          if (nd) { dst += nd; sp_u64_write_back(dst, uv); }
          if (left && spad) { memset(dst, ' ', (size_t)spad); dst += spad; }
          out += (size_t)total;
          continue;
        }
        char fmt_use[80];
        memcpy(fmt_use, spec, sl - 1);
        fmt_use[sl - 1] = 'l'; fmt_use[sl] = 'l'; fmt_use[sl + 1] = conv; fmt_use[sl + 2] = 0;
        wn = snprintf(tmp, sizeof(tmp), fmt_use, lv);
        if (wn >= (int)sizeof(tmp) && (wide = (char *)malloc((size_t)wn + 1)) != NULL)
          snprintf(wide, (size_t)wn + 1, fmt_use, lv);
        else if (wn >= (int)sizeof(tmp)) wn = (int)sizeof(tmp) - 1;
      }
      else {
        wn = sp_fmt_binary(spec, sl, conv, lv, tmp, sizeof(tmp));
        /* it stops at the buffer's end: a wider field is formatted again */
        for (size_t wsz = sizeof(tmp) * 2; wn >= (int)(wsz / 2) && wsz <= ((size_t)1 << 30); wsz *= 2) {
          char *w2 = (char *)realloc(wide, wsz);
          if (!w2) { wn = (int)sizeof(tmp); free(wide); wide = NULL; break; }
          wide = w2;
          wn = sp_fmt_binary(spec, sl, conv, lv, wide, wsz);
        }
        if (wn < 0) {
          free(wide);
          sp_raise_cls("ArgumentError", wn == -2 ? "precision too big" : "width too big");
        }
      }
      }
    }
/* (SP_FMT_NO_FLOAT: the _nf copy, called where the literal format has no
   float conversion, so this arm and the float parser and printer it names
   stay out of the link) */
#ifndef SP_FMT_NO_FLOAT
else if (conv == 'f' || conv == 'e' || conv == 'E' || conv == 'g' || conv == 'G' ||
         conv == 'a' || conv == 'A') {
      /* an Integer under %f is its own digits and then the precision's zeros,
         as CRuby lays it out: through a double, one past 2**53 printed a
         neighbour (9007199254740993 as ...992.0) */
      if (conv == 'f' && (v.tag == SP_TAG_INT || (v.tag == SP_TAG_BIGINT && v.v.p))) {
        int left = 0, plus = 0, space = 0, zero = 0, width = 0, prec = 6, in_prec = 0;
        for (size_t fi = 1; fi + 1 < sl; fi++) {
          char fc = spec[fi];
          if (fc == '-') left = 1;
          else if (fc == '+') plus = 1;
          else if (fc == ' ') space = 1;
          else if (fc == '0' && !in_prec && width == 0) zero = 1;
          else if (fc == '.') { in_prec = 1; prec = 0; }
          else if (fc >= '0' && fc <= '9') {
            int *np = in_prec ? &prec : &width;
            if (*np > (INT32_MAX - (fc - '0')) / 10) {
              sp_raise_cls("ArgumentError", in_prec ? "precision too big" : "width too big");
            }
            *np = *np * 10 + (fc - '0');
          }
        }
        char ib[24]; const char *ds; int neg;
        if (v.tag == SP_TAG_INT) {
          neg = v.v.i < 0;
          uint64_t uv = neg ? (uint64_t)(-(v.v.i + 1)) + 1ULL : (uint64_t)v.v.i;
          int n = sp_u64_ndigits(uv);
          sp_u64_write_back(ib + n, uv); ib[n] = 0; ds = ib;
        }
        else {
          ds = sp_bigint_to_s_base((sp_Bigint *)v.v.p, 10);
          neg = ds[0] == '-';
          if (neg) ds++;
        }
        size_t nd = strlen(ds);
        char sign = neg ? '-' : plus ? '+' : space ? ' ' : 0;
        size_t body = (sign ? 1 : 0) + nd + (prec > 0 ? 1 + (size_t)prec : 0);
        size_t pad = (size_t)width > body ? (size_t)width - body : 0;
        SP_FMT_ENSURE(body + pad);
        char *dst = buf + out;
        if (!left && !zero && pad) { memset(dst, ' ', pad); dst += pad; }
        if (sign) *dst++ = sign;
        if (!left && zero && pad) { memset(dst, '0', pad); dst += pad; }
        memcpy(dst, ds, nd); dst += nd;
        if (prec > 0) { *dst++ = '.'; memset(dst, '0', (size_t)prec); dst += prec; }
        if (left && pad) { memset(dst, ' ', pad); dst += pad; }
        out += body + pad;
        continue;
      }
      char fmt_use[80];
      memcpy(fmt_use, spec, sl); fmt_use[sl] = 0;
      double dv = 0;
      if (v.tag == SP_TAG_FLT) dv = v.v.f;
      else if (v.tag == SP_TAG_INT) dv = (double)v.v.i;
      else if (sp_poly_is_rational(v)) dv = sp_poly_to_f_with_rational(v);
      else if (v.tag == SP_TAG_BIGINT) dv = sp_poly_to_f(v);
      /* a String converts the way Float() does; anything else is not a number
         and CRuby refuses rather than formatting a zero (#4010) */
      else if (sp_rbval_is_string(v)) dv = (double)sp_str_to_f_strict(text ? text : sp_str_empty);
      /* a user object converts through its #to_f, which may allocate */
      else if (sp_poly_is_user_obj(v)) {
        SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
        dv = sp_poly_Float_ex(v, 1).v;
      }
      else { sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", sp_convert_src_name(v))); }
      /* Ruby prints non-finite floats as Inf/-Inf/NaN (C printf lowercases) */
      if (!isfinite(dv)) {
        /* the spec's flags and width apply as CRuby's do: `+` or a space signs
           Inf and NaN, `-` pads on the right, a width pads with spaces (the 0
           flag pads with spaces too) */
        int plus = 0, space = 0, left = 0, width = 0;
        const char *q = strchr(fmt_use, '%');
        if (q) {
          q++;
          for (; *q == '+' || *q == '-' || *q == ' ' || *q == '0' || *q == '#'; q++) {
            if (*q == '+') plus = 1;
            else if (*q == ' ') space = 1;
            else if (*q == '-') left = 1;
          }
          while (*q >= '0' && *q <= '9' && width < 100000) width = width * 10 + (*q++ - '0');
        }
        const char *word = isnan(dv) ? "NaN" : "Inf";
        const char *sign = (!isnan(dv) && dv < 0) ? "-" : plus ? "+" : space ? " " : "";
        int bodyn = (int)(strlen(sign) + 3);
        int pad = width > bodyn ? width - bodyn : 0;
        if (pad > (int)sizeof(tmp) - 8) pad = (int)sizeof(tmp) - 8;
        wn = snprintf(tmp, sizeof(tmp), "%*s%s%s%*s", left ? 0 : pad, "", sign, word, left ? pad : 0, "");
      }
      /* pinned "C" locale so the decimal point is always '.', not the process
         locale's separator (the printf field/flag machinery stays libc's) */
      else wn = sp_snprintf_ruby_float(tmp, sizeof(tmp), fmt_use, dv);
      /* `%.2f` of 1e300 is over 300 characters: snprintf answered the full
         length and tmp held only its first 255, and the copy below read past
         it (DBL_MAX printed stack bytes) */
      if (wn >= (int)sizeof(tmp) && isfinite(dv)) {
        wide = (char *)malloc((size_t)wn + 1);
        if (wide) sp_snprintf_ruby_float(wide, (size_t)wn + 1, fmt_use, dv);
        else wn = (int)sizeof(tmp) - 1;
      }
    }
#endif
else if (conv == 's' || conv == 'p') {
      /* %s is to_s, %p is inspect -- for every tag (symbols, arrays, hashes,
         booleans, user objects), not just the scalar three. Hash/Array to_s
         is its inspect, which sp_poly_to_s already returns. %p is the same
         conversion over the inspect text (C's %p is a pointer). */
      const char *sv = (conv == 's') ? (text ? text : sp_poly_to_s(v)) : sp_poly_inspect(v);
      if (!sv) sv = "";
      /* The field is composed by hand: snprintf's %s counts BYTES, so a width
         or a precision fell in the middle of a multibyte character (`%.1s` of
         "日本" cut it in half, `%-6s` padded it by its byte count), it stops at
         an embedded NUL, and a field wider than the 256-byte buffer it wrote
         into was copied out of that buffer whole. CRuby's width and precision
         count characters, as String#length does; the value's length in bytes
         is its own (an embedded NUL is a byte of the string, #4632). The '0',
         '+', ' ' and '#' flags mean nothing to a String. */
      size_t svl = sp_str_byte_len(sv);
      /* Check the full argument before applying precision. A truncated
         non-ASCII suffix cannot affect the next conversion. */
      int had_non_ascii = acc_non_ascii;
      sp_fmt_enc_step(&enc, &acc_non_ascii, sv, svl);
      if (sl == 2) {
        SP_FMT_ENSURE(svl);
        if (svl) memcpy(buf + out, sv, svl);
        out += svl;
        continue;
      }
      int left = 0, width = 0, prec = -1, in_prec = 0;
      for (size_t fi = 1; fi + 1 < sl; fi++) {
        char fc = spec[fi];
        if (fc == '-') left = 1;
        else if (fc == '.') { in_prec = 1; prec = 0; }
        else if (fc >= '0' && fc <= '9') {
          int *np = in_prec ? &prec : &width;
          if (*np > (INT32_MAX - (fc - '0')) / 10) {
            sp_raise_cls("ArgumentError", in_prec ? "precision too big" : "width too big");
          }
          *np = *np * 10 + (fc - '0');
        }
      }
      if (width == 0 && prec < 0) {
        SP_FMT_ENSURE(svl);
        if (svl) memcpy(buf + out, sv, svl);
        out += svl;
        continue;
      }
      sp_int nch;
      if (sp_str_is_ascii7(sv) || sp_str_is_binary(sv)) {
        nch = (sp_int)svl;
        if (prec >= 0 && prec < nch) { svl = (size_t)prec; nch = prec; }
      }
      else {
        nch = sp_str_length(sv);
        if (prec >= 0 && prec < nch) { svl = sp_utf8_byte_offset(sv, prec); nch = prec; }
      }
      if (prec >= 0 && !had_non_ascii && acc_non_ascii)
        acc_non_ascii = !sp_bytes_all_ascii(sv, svl);
      size_t pad = (sp_int)width > nch ? (size_t)((sp_int)width - nch) : 0;
      SP_FMT_ENSURE(svl + pad);
      if (!left && pad) { memset(buf + out, ' ', pad); out += pad; }
      if (svl) { memcpy(buf + out, sv, svl); out += svl; }
      if (left && pad) { memset(buf + out, ' ', pad); out += pad; }
      continue;
    }
else if (conv == 'c') {
      /* an Integer is a codepoint (UTF-8 encoded), a String contributes its
         first whole character -- not a single truncated byte (#3083) */
      char cbuf[8]; int clen = 0;
      if (text) {
        size_t len = sp_str_byte_len(text);
        if (len) {
          int non_ascii = acc_non_ascii;
          sp_fmt_enc_step(&enc, &non_ascii, text, len);
          clen = sp_str_encoding_mode_of(text) == SP_STR_UTF8 ? sp_utf8_advance(text) : 1;
          if ((size_t)clen > len) clen = (int)len;
          memcpy(cbuf, text, (size_t)clen);
        }
      }
      else {
        /* anything else converts as NUM2INT does (a Float truncated), and a
           codepoint UTF-8 has no character for is CRuby's "invalid character" */
        long long cp = 0;
        if (v.tag == SP_TAG_FLT && !(v.v.f >= (sp_float)INTPTR_MIN && v.v.f < -(sp_float)INTPTR_MIN)) {
          sp_float_arg_check(v.v.f);
        }
        if (v.tag == SP_TAG_INT) cp = (long long)v.v.i;
        else if (v.tag == SP_TAG_FLT) cp = (long long)v.v.f;
        else if (v.tag == SP_TAG_NIL) { sp_raise_nil_to_int(0); }
        else if (v.tag == SP_TAG_BIGINT) { sp_raise_cls("RangeError", "bignum too big to convert into 'long'"); }
        /* a Rational truncates, as NUM2INT reads it */
        else if (sp_poly_is_rational(v) || sp_poly_is_brat(v)) {
          SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
          cp = (long long)sp_poly_Integer(v);
        }
        /* a program object converts through its #to_int */
        else if (sp_poly_is_user_obj(v)) {
          SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
          cp = (long long)sp_poly_arg_int_chk(v);
        }
        else {
          sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_convert_src_name(v)));
        }
        if (cp < INT32_MIN || cp > INT32_MAX) {
          sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", cp, cp < 0 ? "small" : "big"));
        }
        if (cp < 0 || (enc == SP_STR_UTF8 && cp > 0x10FFFF)) { sp_raise_cls("ArgumentError", "invalid character"); }
        if (enc != SP_STR_UTF8) {
          if (cp > 255) sp_raise_cls("RangeError", sp_sprintf("%lld out of char range", cp));
          /* An integer above 127 in a US-ASCII format emits one binary byte. */
          if (cp >= 128) enc = SP_STR_BINARY;
          cbuf[0] = (char)cp;
          clen = 1;
        } else clen = sp_utf8_encode((uint32_t)cp, cbuf);
      }
      if (clen && (unsigned char)cbuf[0] >= 0x80) acc_non_ascii = 1;
      /* An empty String occupies no column. A NUL character occupies one. */
      int left = 0, width = 0;
      for (size_t fi = 1; fi + 1 < sl && spec[fi] != '.'; fi++) {
        char fc = spec[fi];
        if (fc == '-') left = 1;
        else if (fc >= '0' && fc <= '9') {
          if (width > (INT32_MAX - (fc - '0')) / 10) { sp_raise_cls("ArgumentError", "width too big"); }
          width = width * 10 + (fc - '0');
        }
      }
      int columns = clen != 0;
      size_t pad = width > columns ? (size_t)(width - columns) : 0;
      SP_FMT_ENSURE((size_t)clen + pad);
      if (!left && pad) { memset(buf + out, ' ', pad); out += pad; }
      memcpy(buf + out, cbuf, (size_t)clen); out += (size_t)clen;
      if (left && pad) { memset(buf + out, ' ', pad); out += pad; }
      continue;
    }
else {
      /* CRuby: an unknown / truncated conversion is a hard error */
      if (conv)
        sp_raise_cls("ArgumentError", sp_sprintf("malformed format string - %%%c", conv));
      else
        sp_raise_cls("ArgumentError", "incomplete format specifier; use %% (double %) instead");
      return "";
    }
    if (wn < 0) { free(wide); continue; }
    SP_FMT_ENSURE((size_t)wn);
    memcpy(buf + out, wide ? wide : tmp, (size_t)wn); out += (size_t)wn;
    free(wide);
  }
  buf[out] = 0;
  char *r;
  if (held && cap - out <= out / 4) { r = (char *)held; sp_str_set_len(r, out); }   /* (held is buf here; gcc takes buf for sb) */
  else { r = sp_str_alloc(out); if (out) memcpy(r, buf, out); }
  return sp_str_apply_encoding(r, enc);
#undef SP_FMT_ENSURE
#undef SP_FMT_FAIL
#undef SP_FMT_NEXT_ARG
#undef SP_FMT_NTH_ARG
}
