/* One-shot ASN.1 DER. Included after the package's shared output helper. */
#include <errno.h>
static SP_TLS sp_x509_out sp_asn1_out;

/* A BIT STRING's unused-bit count. OpenSSL 4 made ASN1_STRING opaque, so
   there it goes through ASN1_BIT_STRING_get_length and _set1; before 4, and
   in LibreSSL, it is the low bits of the flags word. _set1 refuses two
   values the flags word took -- padding bits that are not zero, and unused
   bits in an empty string -- so it is handed the bytes i2d wrote from the
   flags word: the padding cleared, and an empty string with none unused.
   _get_length refuses the second of those too, which d2i still reads (03
   01 07), so a decoded count it refuses is the encoding's own first content
   octet, the count the flags word answered before 4. */
#if !defined(LIBRESSL_VERSION_NUMBER) && OPENSSL_VERSION_NUMBER >= 0x40000000L
static int sp_asn1_bits_set(ASN1_BIT_STRING *bits, const char *data, size_t size, int unused) {
  if (size == 0) return ASN1_BIT_STRING_set1(bits, (const uint8_t *)"", 0, 0);
  uint8_t *bytes = OPENSSL_malloc(size);
  if (!bytes) return 0;
  memcpy(bytes, data, size);
  bytes[size - 1] &= (uint8_t)(0xff << unused);
  int ok = ASN1_BIT_STRING_set1(bits, bytes, size, unused);
  OPENSSL_free(bytes);
  return ok;
}

static int sp_asn1_bits_unused(const ASN1_BIT_STRING *bits, const unsigned char *der, long size) {
  size_t length = 0;
  int unused = 0;
  if (ASN1_BIT_STRING_get_length(bits, &length, &unused)) return unused;
  long content = 0;
  int tag = 0, xclass = 0;
  int form = ASN1_get_object(&der, &content, &tag, &xclass, size);
  return !(form & 0x80) && !(form & V_ASN1_CONSTRUCTED) && content > 0 ? der[0] & 7 : 0;
}
#else
static int sp_asn1_bits_set(ASN1_BIT_STRING *bits, const char *data, size_t size, int unused) {
  if (!ASN1_BIT_STRING_set(bits, (unsigned char *)data, (int)size)) return 0;
  bits->flags = (bits->flags & ~(ASN1_STRING_FLAG_BITS_LEFT | 7)) | ASN1_STRING_FLAG_BITS_LEFT | unused;
  return 1;
}

static int sp_asn1_bits_unused(const ASN1_BIT_STRING *bits, const unsigned char *der, long size) {
  (void)der; (void)size;
  return (int)(bits->flags & 7);
}
#endif

static ASN1_OBJECT *sp_asn1_object(const char *name, int required) {
  if (!name) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  if (memchr(name, 0, sp_str_byte_len(name)))
    sp_raise_cls("ArgumentError", "string contains null byte");
  ERR_clear_error();
  ASN1_OBJECT *object = OBJ_txt2obj(name, 0);
  if (!object && required) sp_raise_cls("OpenSSL::ASN1::ASN1Error", "invalid OBJECT ID");
  return object;
}

const char *sp_openssl_asn1_name(const char *name, sp_int form) {
  ASN1_OBJECT *object = sp_asn1_object(name, !form);
  int nid = object ? OBJ_obj2nid(object) : NID_undef, length;
  const char *text = form == 1 ? OBJ_nid2sn(nid) : OBJ_nid2ln(nid);
  if (!form) length = OBJ_obj2txt(NULL, 0, object, 1);
  else length = nid == NID_undef || !text ? 0 : (int)strlen(text);
  int ok = length >= 0 && length < INT_MAX && sp_x509_room(&sp_asn1_out, (size_t)length + 1);
  if (ok && !form) OBJ_obj2txt(sp_asn1_out.p, length + 1, object, 1);
  else if (ok && length) memcpy(sp_asn1_out.p, text, (size_t)length);
  ASN1_OBJECT_free(object);
  if (!ok) sp_raise_cls("OpenSSL::ASN1::ASN1Error", "OBJ_obj2txt failed");
  sp_ffi_bin_len = length;
  return sp_asn1_out.p;
}

const char *sp_openssl_asn1_der(sp_int tag, const char *data, sp_int unused) {
  if (!data) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  size_t size = sp_str_byte_len(data);
  if (size > INT_MAX - 16) sp_raise_cls("RangeError", "ASN.1 value too large");
  ASN1_OBJECT *object = NULL;
  ASN1_INTEGER *integer = NULL;
  ASN1_BIT_STRING *bits = NULL;
  BIGNUM *bn = NULL;
  int length = -1;
  ERR_clear_error();
  /* For a constructed context-specific value Ruby supplies the low-tag
     identifier octet. libcrypto writes the length as for a SEQUENCE. */
  int context = tag >= 0xa0 && tag < 0xbf;
  int number = context ? (int)tag & 31 : (int)tag;
  int text = tag == V_ASN1_OCTET_STRING || tag == V_ASN1_UTF8STRING;
  if (tag == V_ASN1_OBJECT) {
    object = sp_asn1_object(data, 1);
    length = i2d_ASN1_OBJECT(object, NULL);
  } else if (tag == V_ASN1_INTEGER) {
    if (BN_dec2bn(&bn, data)) integer = BN_to_ASN1_INTEGER(bn, NULL);
    if (integer) length = i2d_ASN1_INTEGER(integer, NULL);
  } else if (tag == V_ASN1_BIT_STRING) {
    if (unused < 0 || unused > 7)
      sp_raise_cls("OpenSSL::ASN1::ASN1Error", "unused_bits for a bitstring value must be in the range 0 to 7");
    bits = ASN1_BIT_STRING_new();
    if (bits && sp_asn1_bits_set(bits, data, size, (int)unused))
      length = i2d_ASN1_BIT_STRING(bits, NULL);
  } else if (tag == V_ASN1_SEQUENCE || context || text)
    length = ASN1_object_size(!text, (int)size, number);
  int ok = length > 0 && sp_x509_room(&sp_asn1_out, (size_t)length);
  if (ok) {
    unsigned char *out = (unsigned char *)sp_asn1_out.p;
    if (object) ok = i2d_ASN1_OBJECT(object, &out) == length;
    else if (integer) ok = i2d_ASN1_INTEGER(integer, &out) == length;
    else if (bits) ok = i2d_ASN1_BIT_STRING(bits, &out) == length;
    else {
      ASN1_put_object(&out, !text, (int)size, number,
                      context ? V_ASN1_CONTEXT_SPECIFIC : V_ASN1_UNIVERSAL);
      memcpy(out, data, size);
    }
  }
  ASN1_OBJECT_free(object);
  ASN1_INTEGER_free(integer);
  ASN1_BIT_STRING_free(bits);
  BN_free(bn);
  if (!ok) sp_raise_cls("OpenSSL::ASN1::ASN1Error", "ASN.1 encoding failed");
  sp_ffi_bin_len = length;
  return sp_asn1_out.p;
}

/* Keep the numeric value across the FFI boundary, including boxed bigints.
   Runtime scalar formatting bypasses Ruby's overridable Integer#to_s. */
const char *sp_openssl_asn1_integer(sp_RbVal value) {
  SP_GC_ROOT_RBVAL(value);
  const char *decimal = sp_openssl_integer_decimal(value);
  return sp_openssl_asn1_der(V_ASN1_INTEGER, decimal, 0);
}

static void sp_asn1_decode_error(const char *prefix) {
  const char *reason = ERR_reason_error_string(ERR_peek_last_error());
  char message[256];
  snprintf(message, sizeof message, "%s%s%s", prefix, *prefix ? ": " : "",
           reason ? reason : "ASN.1 decoding failed");
  ERR_clear_error();
  sp_raise_cls("OpenSSL::ASN1::ASN1Error", message);
}

static void sp_asn1_decode_unavailable(const char *form, int tag) {
  const char *type = tag == V_ASN1_INTEGER ? "Integer" : tag == V_ASN1_BIT_STRING ? "BitString" :
    tag == V_ASN1_OBJECT ? "ObjectId" : tag == V_ASN1_SEQUENCE ? "Sequence" :
    tag == V_ASN1_OCTET_STRING ? "OctetString" : tag == V_ASN1_NULL ? "Null" :
    tag == V_ASN1_SET ? "Set" : tag == V_ASN1_BOOLEAN ? "Boolean" : "tag";
  char message[160];
  snprintf(message, sizeof message, "ASN.1 %s%s%s (tag %d) is unavailable",
           form, *form ? " " : "", type, tag);
  sp_raise_cls("NotImplementedError", message);
}

/* Every span is bounded by its parent, not just by the input String. */
sp_int sp_openssl_asn1_decode_info(const char *der, sp_int offset, sp_int limit, sp_int part) {
  size_t size = der ? sp_str_byte_len(der) : 0;
  if (!der || offset < 0 || limit < offset || (size_t)limit > size)
    sp_raise_cls("OpenSSL::ASN1::ASN1Error", "invalid ASN.1 bounds");
  const unsigned char *start = (const unsigned char *)der + offset, *p = start;
  long length = 0;
  int tag, klass;
  ERR_clear_error();
  int flags = ASN1_get_object(&p, &length, &tag, &klass, (long)(limit - offset));
  if (flags & 0x80) sp_asn1_decode_error("");
  if (flags & 1) sp_asn1_decode_unavailable("indefinite-length", tag);
  if (length < 0 || length > limit - offset - (p - start))
    sp_raise_cls("OpenSSL::ASN1::ASN1Error", "too long");
  if ((*start & 31) == 31) sp_asn1_decode_unavailable("high-tag-number", tag);
  if (klass != V_ASN1_UNIVERSAL)
    sp_asn1_decode_unavailable(klass == V_ASN1_CONTEXT_SPECIFIC ? "context-specific" :
                             klass == V_ASN1_APPLICATION ? "application" : "private", tag);
  if (tag == V_ASN1_SEQUENCE && !(flags & V_ASN1_CONSTRUCTED))
    sp_asn1_decode_unavailable("primitive", tag);
  if ((flags & V_ASN1_CONSTRUCTED) && tag != V_ASN1_SEQUENCE)
    sp_asn1_decode_unavailable("constructed", tag);
  if (tag != V_ASN1_SEQUENCE && tag != V_ASN1_INTEGER && tag != V_ASN1_OBJECT && tag != V_ASN1_BIT_STRING)
    sp_asn1_decode_unavailable("", tag);
  sp_int end = offset + (p - start) + length;
  if (part == 3 && end != limit) {
    char message[160];
    snprintf(message, sizeof message,
             "Type mismatch. Total bytes read: %ld Bytes available: %ld Offset: %ld",
             (long)end, (long)limit, (long)end);
    sp_raise_cls("OpenSSL::ASN1::ASN1Error", message);
  }
  return part == 0 ? tag : part == 1 ? offset + (p - start) : end;
}

sp_RbVal sp_openssl_asn1_decode_integer(const char *der) {SP_GC_ROOT_STR(der);
  const unsigned char *p = (const unsigned char *)der;
  ERR_clear_error();
  ASN1_INTEGER *integer = d2i_ASN1_INTEGER(NULL, &p, (long)sp_str_byte_len(der));
  if (!integer) sp_asn1_decode_error("");
  BIGNUM *bn = ASN1_INTEGER_to_BN(integer, NULL);
  ASN1_INTEGER_free(integer);
  if (!bn) sp_asn1_decode_error("");
  return sp_openssl_bn_answer(bn);
}

/* A byte prefix carries OID name presence or the bit string's unused bits. */
const char *sp_openssl_asn1_decode_value(const char *der, sp_int tag) {
  const unsigned char *p = (const unsigned char *)der;
  long size = (long)sp_str_byte_len(der);
  int length = -1, ok = 0;
  ERR_clear_error();
  if (tag == V_ASN1_OBJECT) {
    ASN1_OBJECT *object = d2i_ASN1_OBJECT(NULL, &p, size);
    if (!object) sp_asn1_decode_error("d2i_ASN1_OBJECT");
    int nid = OBJ_obj2nid(object);
    const char *name = nid == NID_undef ? NULL : OBJ_nid2sn(nid);
    length = name ? (int)strlen(name) : OBJ_obj2txt(NULL, 0, object, 1);
    ok = length >= 0 && length < INT_MAX - 1 && sp_x509_room(&sp_asn1_out, (size_t)length + 2);
    if (ok) {
      sp_asn1_out.p[0] = name != NULL;
      if (name) memcpy(sp_asn1_out.p + 1, name, (size_t)length);
      else OBJ_obj2txt(sp_asn1_out.p + 1, length + 1, object, 1);
      length++;
    }
    ASN1_OBJECT_free(object);
  } else {
    ASN1_BIT_STRING *bits = d2i_ASN1_BIT_STRING(NULL, &p, size);
    if (!bits) sp_asn1_decode_error("d2i_ASN1_BIT_STRING");
    length = ASN1_STRING_length(bits);
    int unused = sp_asn1_bits_unused(bits, (const unsigned char *)der, size);
    const unsigned char *bytes = ASN1_STRING_get0_data(bits);
    ok = length >= 0 && length < INT_MAX &&
         sp_x509_room(&sp_asn1_out, (size_t)length + 1);
    if (ok) {
      sp_asn1_out.p[0] = (char)unused;
      if (length) memcpy(sp_asn1_out.p + 1, bytes, (size_t)length);
      length++;
    }
    ASN1_BIT_STRING_free(bits);
  }
  if (!ok) sp_raise_cls("OpenSSL::ASN1::ASN1Error", "ASN.1 decoding failed");
  sp_ffi_bin_len = length;
  return sp_asn1_out.p;
}

/* ASN1.traverse: every header of `der` in the order CRuby's decoder meets
   them, as records of depth, offset, header length, length (four big-endian
   32-bit words), the constructed bit, the tag class (0 to 3) and the tag (one
   more word), behind a count; then one byte that is 1 where the decoder
   stopped, and its message. A primitive of a universal type CRuby decodes is
   decoded here too, so the same input stops at the same header. */
typedef struct { size_t at; uint32_t count; char err[256]; int failed; } sp_asn1_walk;

static void sp_asn1_walk_fail(sp_asn1_walk *w, const char *what) {
  unsigned long e = ERR_peek_last_error();
  const char *reason = e ? ERR_reason_error_string(e) : NULL;
  if (what && reason) snprintf(w->err, sizeof w->err, "%s: %s", what, reason);
  else snprintf(w->err, sizeof w->err, "%s", what ? what : reason ? reason : "");
  ERR_clear_error();
  w->failed = 1;
}

static void sp_asn1_walk_prim(sp_asn1_walk *w, const unsigned char *der, long size, int tag) {
  const unsigned char *p = der;
  switch (tag) {
  case V_ASN1_EOC:
    if (size != 2 || der[0] || der[1]) sp_asn1_walk_fail(w, NULL);
    break;
  case V_ASN1_BOOLEAN:
    if (size != 3) { ERR_clear_error(); sp_asn1_walk_fail(w, "invalid length for BOOLEAN"); }
    else if (der[0] != 1 || der[1] != 1) { ERR_clear_error(); sp_asn1_walk_fail(w, "invalid BOOLEAN"); }
    break;
  case V_ASN1_INTEGER: {
    ASN1_INTEGER *v = d2i_ASN1_INTEGER(NULL, &p, size);
    if (!v) sp_asn1_walk_fail(w, NULL);
    ASN1_INTEGER_free(v);
    break;
  }
  case V_ASN1_ENUMERATED: {
    ASN1_ENUMERATED *v = d2i_ASN1_ENUMERATED(NULL, &p, size);
    if (!v) sp_asn1_walk_fail(w, NULL);
    ASN1_ENUMERATED_free(v);
    break;
  }
  case V_ASN1_BIT_STRING: {
    ASN1_BIT_STRING *v = d2i_ASN1_BIT_STRING(NULL, &p, size);
    if (!v) sp_asn1_walk_fail(w, "d2i_ASN1_BIT_STRING");
    ASN1_BIT_STRING_free(v);
    break;
  }
  case V_ASN1_NULL: {
    ASN1_NULL *v = d2i_ASN1_NULL(NULL, &p, size);
    if (!v) sp_asn1_walk_fail(w, NULL);
    ASN1_NULL_free(v);
    break;
  }
  case V_ASN1_OBJECT: {
    ASN1_OBJECT *v = d2i_ASN1_OBJECT(NULL, &p, size);
    if (!v) sp_asn1_walk_fail(w, "d2i_ASN1_OBJECT");
    ASN1_OBJECT_free(v);
    break;
  }
  case V_ASN1_UTCTIME:
  case V_ASN1_GENERALIZEDTIME: {
    ASN1_TIME *v = d2i_ASN1_TIME(NULL, &p, size);
    int64_t epoch;
    if (!v) sp_asn1_walk_fail(w, NULL);
    /* (sp_x509_time_epoch: ASN1_TIME_to_tm, or what a libcrypto without it has) */
    else if (!sp_x509_time_epoch(v, &epoch)) sp_asn1_walk_fail(w, "ASN1_TIME_to_tm");
    ASN1_TIME_free(v);
    break;
  }
  default:
    break;
  }
}

/* A constructed value the walk is inside: its lengths, the bytes read of it
   and the bytes its contents still have. */
typedef struct { long len, hlen, read, available; int indefinite, eoc; } sp_asn1_open;

/* One value at *pp, as ossl_asn1_decode0 reads it: the bytes it read, or -1
   where it stopped. The values a constructed one holds are walked from a
   list on the heap, so the nesting of the input does not grow the C stack. */
static long sp_asn1_walk_value(sp_asn1_walk *w, const unsigned char **pp, long length, long *offset) {
  sp_asn1_open *open = NULL;
  int nopen = 0, copen = 0;
  long off = *offset, result = -1;
  for (;;) {
    const unsigned char *start = *pp, *p = start;
    long len = 0, hlen, read = 0;
    int tag, klass, j, eoc = 0, done = 0;
    j = ASN1_get_object(&p, &len, &tag, &klass, length);
    if (j & 0x80) { sp_asn1_walk_fail(w, NULL); break; }
    if (len > length) { sp_asn1_walk_fail(w, "value is too short"); break; }
    hlen = p - start;
    /* Keep the full blob (records, status byte, and any error text) within
       sp_ffi_bin_len's int range before allocating or appending another record. */
    if (w->at > (size_t)INT_MAX - 22 - 1 - sizeof w->err) {
      snprintf(w->err, sizeof w->err, "ASN.1 traversal output too large");
      w->failed = 1;
      break;
    }
    if (!sp_x509_room(&sp_asn1_out, w->at + 22 + 1 + sizeof w->err)) {
      snprintf(w->err, sizeof w->err, "out of memory");
      w->failed = 1;
      break;
    }
    unsigned char *o = (unsigned char *)sp_asn1_out.p + w->at;
    int cls = (klass & V_ASN1_PRIVATE) == V_ASN1_PRIVATE ? 3 : (klass & V_ASN1_CONTEXT_SPECIFIC) ? 2 :
              (klass & V_ASN1_APPLICATION) ? 1 : 0;
    sp_put_be32(o, (uint32_t)nopen);
    sp_put_be32(o + 4, (uint32_t)off);
    sp_put_be32(o + 8, (uint32_t)hlen);
    sp_put_be32(o + 12, (uint32_t)len);
    o[16] = (j & V_ASN1_CONSTRUCTED) ? 1 : 0;
    o[17] = (unsigned char)cls;
    sp_put_be32(o + 18, (uint32_t)tag);
    w->at += 22;
    w->count++;
    if (j & V_ASN1_CONSTRUCTED) {
      if (nopen == copen) {
        int nc = copen ? copen * 2 : 16;
        sp_asn1_open *grown = (sp_asn1_open *)realloc(open, sizeof *open * (size_t)nc);
        if (!grown) {
          snprintf(w->err, sizeof w->err, "out of memory");
          w->failed = 1;
          break;
        }
        open = grown; copen = nc;
      }
      int indefinite = j == 0x21;
      open[nopen++] = (sp_asn1_open){ len, hlen, 0, indefinite ? length - hlen : len, indefinite,
                                       cls == 0 && tag == V_ASN1_EOC };
      *pp += hlen;
      off += hlen;
    } else {
      if ((j & 1) && len == 0) {
        ERR_clear_error();
        sp_asn1_walk_fail(w, "indefinite length for primitive value");
        break;
      }
      ERR_clear_error();
      if (cls == 0 && tag <= 30) {
        sp_asn1_walk_prim(w, start, hlen + len, tag);
        if (w->failed) break;
        eoc = tag == V_ASN1_EOC;
      }
      *pp += hlen + len;
      read = hlen + len;
      off += hlen + len;
      done = 1;
    }
    /* a value read is its parent's; a parent with no contents left is read too */
    int more = 0;
    while (!w->failed && !more) {
      sp_asn1_open *f = nopen ? &open[nopen - 1] : NULL;
      int closed = 0;
      if (done) {
        if (!f) { result = read; break; }
        f->read += read;
        f->available -= read;
        if (f->indefinite) {
          if (eoc) closed = 1;
          else if (f->available == 0) {
            ERR_clear_error();
            sp_asn1_walk_fail(w, "EOC missing in indefinite length encoding");
            break;
          }
        }
      }
      if (!closed && f->available > 0) { length = f->available; more = 1; break; }
      read = f->read + f->hlen;
      if (f->len != 0 && read != f->hlen + f->len) {
        snprintf(w->err, sizeof w->err, "Type mismatch. Bytes read: %ld Bytes available: %ld", read, f->hlen + f->len);
        w->failed = 1;
        break;
      }
      /* (a constructed universal tag 0 ends an indefinite parent too, as in the gem) */
      eoc = f->eoc;
      nopen--;
      done = 1;
    }
    if (!more) break;
  }
  free(open);
  if (w->failed) return -1;
  *offset = off;
  return result;
}

const char *sp_openssl_asn1_traverse(const char *der) {
  size_t size = der ? sp_str_byte_len(der) : 0;
  if (size > (size_t)INT_MAX / 2) sp_raise_cls("OpenSSL::ASN1::ASN1Error", "ASN.1 data too large");
  sp_asn1_walk w;
  memset(&w, 0, sizeof w);
  w.at = 4;
  const unsigned char *p = (const unsigned char *)der;
  long offset = 0;
  ERR_clear_error();
  if (!sp_x509_room(&sp_asn1_out, 4 + 1 + sizeof w.err)) sp_raise_cls("OpenSSL::ASN1::ASN1Error", "out of memory");
  long read = sp_asn1_walk_value(&w, &p, (long)size, &offset);
  if (!w.failed && size != 0 && (read != (long)size || offset != (long)size)) {
    snprintf(w.err, sizeof w.err, "Type mismatch. Total bytes read: %ld Bytes available: %ld Offset: %ld",
             read, (long)size, offset);
    w.failed = 1;
  }
  size_t n = w.failed ? strlen(w.err) : 0;
  sp_put_be32((unsigned char *)sp_asn1_out.p, w.count);
  sp_asn1_out.p[w.at] = (char)w.failed;
  if (n) memcpy(sp_asn1_out.p + w.at + 1, w.err, n);
  sp_ffi_bin_len = (int)(w.at + 1 + n);
  return sp_asn1_out.p;
}
