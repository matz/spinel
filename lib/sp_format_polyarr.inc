/* lib/sp_format_polyarr.inc -- the body of String#% over an Array of
   arguments, compiled twice: as sp_str_format_polyarr in lib/sp_poly_cold.c,
   and as sp_str_format_polyarr_nf, without the float conversions, in
   lib/sp_format_nf.c (SP_FMT_NO_FLOAT). */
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
  size_t out = 0; sp_int idx = 0; const char *p = fmt;
#define SP_FMT_FREE() do { if (buf != sb) free(buf); } while (0)
#define SP_FMT_ENSURE(need) do { \
    size_t _need = (size_t)(need); \
    if (_need >= cap - out) { \
      if (_need > SIZE_MAX - out - 1) { SP_FMT_FREE(); perror("malloc"); exit(1); } \
      size_t _min = out + _need + 1; \
      size_t _nc = _min < (SIZE_MAX / 2 - 64) ? (_min * 2 + 64) : _min; \
      if (cap <= SIZE_MAX / 2 && _nc < cap * 2) _nc = cap * 2; \
      char *_nb = (buf == sb) ? (char *)malloc(_nc) : (char *)realloc(buf, _nc); \
      if (!_nb) { SP_FMT_FREE(); perror("malloc"); exit(1); } \
      if (buf == sb && out) memcpy(_nb, sb, out); \
      buf = _nb; cap = _nc; \
    } \
  } while (0)
  int anybin = 0;   /* a BINARY %s argument makes the result BINARY, as CRuby's format does */
  /* CRuby refuses to mix numbered (%1$s), sequential (%s) and named (%<a>d)
     references in one format string (#3723) */
  sp_bool used_numbered = FALSE, used_sequential = FALSE, used_named = FALSE;
  sp_RbVal named_v = sp_box_nil(); SP_GC_ROOT_RBVAL(named_v);
  while (p < pend) {
    if (*p != '%') {
      const char *next = (const char *)memchr(p, '%', (size_t)(pend - p));
      size_t run = next ? (size_t)(next - p) : (size_t)(pend - p);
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
    if (p + 1 < pend && p[1] == 's' && !used_numbered && !used_named && idx < a->len) {
      p += 2;
      used_sequential = TRUE;
      sp_RbVal v = a->data[idx++];
      const char *sv = sp_rbval_string_bytes(v);
      if (!sv) {
        sv = sp_poly_to_s(v);
        if (!sv) sv = "";
      }
      if (sp_str_is_binary(sv)) anybin = 1;
      size_t svl = sp_str_byte_len(sv);
      SP_FMT_ENSURE(svl);
      if (svl) memcpy(buf + out, sv, svl);
      out += svl;
      continue;
    }
    char spec[64]; size_t sl = 0; spec[sl++] = *p++;
    sp_bool this_numbered = FALSE;
    /* positional argument reference: %N$conv selects the Nth (1-based) arg */
    {
      const char *q = p; sp_int argnum = 0; sp_bool overflow = FALSE;
      while (*q >= '0' && *q <= '9') {
        if (sp_int_mul_overflow_p(argnum, 10, &argnum) ||
            sp_int_add_overflow_p(argnum, *q - '0', &argnum)) { overflow = TRUE; break; }
        q++;
      }
      if (!overflow && argnum > 0 && *q == '$') {
        /* (CRuby's words: the number, and the count of unnumbered ones before) */
        if (used_named) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", sp_sprintf("numbered(%lld) after named", (long long)argnum)); }
        if (used_sequential) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", sp_sprintf("numbered(%lld) after unnumbered(%lld)", (long long)argnum, (long long)idx)); }
        idx = argnum - 1; p = q + 1;
        used_numbered = TRUE; this_numbered = TRUE;
      }
    }
    /* %<name>conv / %{name}: named reference into the format's hash argument,
       which may stand anywhere among the flags and width (`%-5<s>s`,
       `%0<n>5d`). %<name> substitutes the value for the conversion that
       follows; %{name} is the conversion itself, the value's to_s, padded as
       a %s when flags came before it. */
    named_v = sp_box_nil();
    sp_bool have_named = FALSE, brace_named = FALSE;
    /* one width and one precision per conversion, as CRuby's sprintf
       checks them: a second width (`%**s`, `%5*s`, `%*5s`) is "width given
       twice", a second `.` "precision given twice", and a width after the
       precision "width after precision" */
    int fw_seen = 0, fprec = 0, in_width_run = 0, after_dot = 0;
    while (p < pend && sl < sizeof(spec) - 8) {
      char c = *p;
      if (c == '*') {
        in_width_run = 0;
        /* the precision's star stands right after the `.` (not `%.<n>*s`) */
        int prec_star = after_dot && spec[sl - 1] == '.';
        if (prec_star) after_dot = 0;
        else {
          if (fw_seen) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "width given twice"); }
          if (fprec) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "width after precision"); }
          fw_seen = 1;
        }
        /* dynamic width / precision: the next positional argument supplies the
           number (a negative width left-justifies, like printf) */
        /* `*N$` takes the Nth argument (1-based), as a numbered reference */
        sp_int wpos = 0; const char *wq = p + 1;
        while (wq < pend && *wq >= '0' && *wq <= '9' && wpos < 100000000) wpos = wpos * 10 + (*wq++ - '0');
        sp_RbVal wv;
        /* (numbered and unnumbered references do not mix, CRuby's messages) */
        if (wpos > 0 && wq < pend && *wq == '$') {
          if (used_sequential) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", sp_sprintf("numbered(%lld) after unnumbered(%lld)", (long long)wpos, (long long)idx)); }
          if (wpos > a->len) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "too few arguments"); }
          wv = a->data[wpos - 1];
          used_numbered = TRUE;
          p = wq;   /* (at the `$`, which the p++ below steps past) */
        }
        else {
          if (used_numbered) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", sp_sprintf("unnumbered(%lld) mixed with numbered", (long long)idx + 1)); }
          if (idx >= a->len) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "too few arguments"); }
          wv = a->data[idx]; idx++;
          used_sequential = TRUE;
        }
        if (wv.tag == SP_TAG_FLT && !(wv.v.f >= (sp_float)INTPTR_MIN && wv.v.f < -(sp_float)INTPTR_MIN)) {
          SP_FMT_FREE(); sp_float_arg_check(wv.v.f);
        }
        long long wnum = 0;
        if (wv.tag == SP_TAG_INT) wnum = (long long)wv.v.i;
        else if (wv.tag == SP_TAG_FLT) wnum = (long long)wv.v.f;
        /* anything else converts as NUM2INT does, through #to_int, and is
           CRuby's TypeError without one (nil, a String), not a width of 0 */
        else {
          SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
          wnum = (long long)sp_poly_arg_int_chk(wv);
        }
        /* an Integer past what a C int holds is CRuby's RangeError, not a size */
        if (wv.tag == SP_TAG_INT && (wnum > INT32_MAX || wnum < INT32_MIN)) {
          SP_FMT_FREE();
          sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'",
                                                wnum, wnum < 0 ? "small" : "big"));
        }
        /* a negative PRECISION is ignored (a negative width left-justifies) */
        if (wnum < 0 && prec_star) { sl--; p++; continue; }
        char wbuf[24]; int wl = snprintf(wbuf, sizeof wbuf, "%lld", wnum);
        if (sl + (size_t)wl < sizeof(spec) - 8) { memcpy(spec + sl, wbuf, (size_t)wl); sl += (size_t)wl; }
        p++;
      }
      /* `N$` after the flags, width or precision (`%*1$.*2$3$d`): the
         argument the conversion takes, a numbered reference. Digits right
         after the `.` are the precision, and a `$` past them is malformed */
      else if (c >= '1' && c <= '9' && !this_numbered && !after_dot && ({
                 const char *dq = p; while (dq < pend && *dq >= '0' && *dq <= '9') dq++;
                 dq < pend && *dq == '$'; })) {
        sp_int argnum = 0;
        while (*p >= '0' && *p <= '9' && argnum < 100000000) argnum = argnum * 10 + (*p++ - '0');
        while (*p >= '0' && *p <= '9') p++;
        p++;   /* the `$` */
        if (used_sequential || used_named) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", sp_sprintf("numbered(%lld) after unnumbered(%lld)", (long long)argnum, (long long)idx)); }
        idx = argnum - 1;
        used_numbered = TRUE; this_numbered = TRUE;
      }
      else if (c == '.') {
        if (fprec) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "precision given twice"); }
        fprec = 1; after_dot = 1; in_width_run = 0;
        spec[sl++] = c; p++;
      }
      else if (c >= '0' && c <= '9') {
        /* a run of digits is the precision after the `.`, the width when
           it starts with 1-9, and a leading `0` the zero flag */
        if (!after_dot && !in_width_run && c != '0') {
          if (fw_seen) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "width given twice"); }
          if (fprec) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "width after precision"); }
          fw_seen = 1; in_width_run = 1;
        }
        else if (!after_dot && !in_width_run) {   /* the zero flag */
          if (fw_seen) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "flag after width"); }
          if (fprec) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "flag after precision"); }
        }
        spec[sl++] = c; p++;
      }
      else if (c == '-' || c == '+' || c == ' ' || c == '#') {
        /* a flag comes ahead of the width and the precision */
        if (fw_seen) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "flag after width"); }
        if (fprec) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "flag after precision"); }
        in_width_run = 0; after_dot = 0; spec[sl++] = c; p++;
      }
      else if ((c == '<' || c == '{') && !have_named) {
        char nclose = (c == '<') ? '>' : '}';
        char nm[64]; size_t nl = 0; const char *q = p + 1;
        while (*q && *q != nclose && nl < sizeof nm - 1) nm[nl++] = *q++;
        nm[nl] = 0;
        if (*q != nclose) break;
        p = q + 1;
        in_width_run = 0; after_dot = 0;   /* digits past the name are a width of their own */
        if (used_numbered || used_sequential) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", sp_sprintf("named%c%s%c after unnumbered(1)", c, nm, nclose)); }
        named_v = sp_fmt_named_ref(a, nm, nclose, buf == sb ? NULL : buf);
        have_named = TRUE;
        used_named = TRUE;
        if (nclose == '}') { brace_named = TRUE; break; }
      }
      else break;
    }
    if (brace_named && sl == 0) {
      const char *sv2 = sp_poly_to_s(named_v);
      size_t svl = sv2 ? strlen(sv2) : 0;
      SP_FMT_ENSURE(svl);
      if (svl) memcpy(buf + out, sv2, svl);
      out += svl;
      continue;
    }
    /* a trailing bare `%` is a malformed format, not a literal (#3723) */
    if (!brace_named && p >= pend) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "incomplete format specifier; use %% (double %) instead"); }
    char conv = brace_named ? 's' : *p++; spec[sl++] = conv;
    /* Ruby's %u is %d: it prints a negative as -N rather than wrapping */
    if (conv == 'u') { conv = 'd'; spec[sl - 1] = 'd'; }
    char tmp[256]; int wn = 0;
    char *wide = NULL;   /* a field longer than tmp, formatted again into the heap */
    sp_RbVal v;
    if (have_named) v = named_v;
    else {
      /* CRuby raises rather than padding a missing argument with nil/0 */
      if (idx >= a->len) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "too few arguments"); }
      if (!this_numbered) {
        if (used_named) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "unnumbered(1) mixed with named"); }
        if (used_numbered) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "unnumbered(1) mixed with numbered"); }
        used_sequential = TRUE;
      }
      v = a->data[idx]; idx++;
    }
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
          SP_FMT_FREE();
          sp_raise_cls("ArgumentError", wn == -2 ? "precision too big" : "width too big");
        }
      }
      else {
      if (v.tag == SP_TAG_FLT && !(v.v.f >= (sp_float)INTPTR_MIN && v.v.f < -(sp_float)INTPTR_MIN)) {
        SP_FMT_FREE(); (void)sp_float_to_i_checked(v.v.f);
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
      else { SP_FMT_FREE(); sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Integer", sp_convert_src_name(v))); }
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
          SP_FMT_FREE();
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
              SP_FMT_FREE();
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
      else { SP_FMT_FREE(); sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", sp_convert_src_name(v))); }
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
      if (conv == 's' && sp_str_is_binary(sv)) anybin = 1;
      /* The field is composed by hand: snprintf's %s counts BYTES, so a width
         or a precision fell in the middle of a multibyte character (`%.1s` of
         "日本" cut it in half, `%-6s` padded it by its byte count), it stops at
         an embedded NUL, and a field wider than the 256-byte buffer it wrote
         into was copied out of that buffer whole. CRuby's width and precision
         count characters, as String#length does; the value's length in bytes
         is its own (an embedded NUL is a byte of the string, #4632). The '0',
         '+', ' ' and '#' flags mean nothing to a String. */
      size_t svl = sp_str_byte_len(sv);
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
            SP_FMT_FREE();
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
        if (text[0]) {
          clen = sp_utf8_advance(text);
          if (clen > 8) clen = 8;
          memcpy(cbuf, text, (size_t)clen);
        }
      }
      else {
        /* anything else converts as NUM2INT does (a Float truncated), and a
           codepoint UTF-8 has no character for is CRuby's "invalid character" */
        long long cp = 0;
        if (v.tag == SP_TAG_FLT && !(v.v.f >= (sp_float)INTPTR_MIN && v.v.f < -(sp_float)INTPTR_MIN)) {
          SP_FMT_FREE(); sp_float_arg_check(v.v.f);
        }
        if (v.tag == SP_TAG_INT) cp = (long long)v.v.i;
        else if (v.tag == SP_TAG_FLT) cp = (long long)v.v.f;
        else if (v.tag == SP_TAG_NIL) { SP_FMT_FREE(); sp_raise_nil_to_int(0); }
        else if (v.tag == SP_TAG_BIGINT) { SP_FMT_FREE(); sp_raise_cls("RangeError", "bignum too big to convert into 'long'"); }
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
          SP_FMT_FREE();
          sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_convert_src_name(v)));
        }
        if (cp < INT32_MIN || cp > INT32_MAX) {
          SP_FMT_FREE();
          sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", cp, cp < 0 ? "small" : "big"));
        }
        if (cp < 0 || cp > 0x10FFFF) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "invalid character"); }
        clen = sp_utf8_encode((uint32_t)cp, cbuf);
      }
      /* the character occupies one column; honor a width and the '-' flag */
      int left = 0, width = 0;
      for (size_t fi = 1; fi + 1 < sl && spec[fi] != '.'; fi++) {
        char fc = spec[fi];
        if (fc == '-') left = 1;
        else if (fc >= '0' && fc <= '9') {
          if (width > (INT32_MAX - (fc - '0')) / 10) { SP_FMT_FREE(); sp_raise_cls("ArgumentError", "width too big"); }
          width = width * 10 + (fc - '0');
        }
      }
      size_t pad = width > 1 ? (size_t)width - 1 : 0;
      SP_FMT_ENSURE((size_t)clen + pad);
      if (!left && pad) { memset(buf + out, ' ', pad); out += pad; }
      memcpy(buf + out, cbuf, (size_t)clen); out += (size_t)clen;
      if (left && pad) { memset(buf + out, ' ', pad); out += pad; }
      continue;
    }
else {
      /* CRuby: an unknown / truncated conversion is a hard error */
      SP_FMT_FREE();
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
  char *r = sp_str_alloc(out); if (out) memcpy(r, buf, out); SP_FMT_FREE(); if (anybin) sp_str_mark_binary(r); return r;
#undef SP_FMT_ENSURE
#undef SP_FMT_FREE
}
