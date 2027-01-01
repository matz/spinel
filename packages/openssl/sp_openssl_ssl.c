/* sp_openssl_ssl.c -- the libssl half of the `openssl` spin package: TLS
   contexts, the handshake, the record-layer reads and writes, and the
   connection's peer, ALPN and SNI answers. The functions here are bound by
   OpenSSL::NativeTLS (openssl.rb), whose object and libssl are linked only
   when the program calls one of them; sp_openssl.c holds the rest of the
   package and everything this file shares with it (sp_openssl.h). */
#include "sp_openssl.h"

/* Per-thread, as sp_ssl_errbuf is: SSL_read decrypts into this before the
   bytes are copied out, and two threads reading two connections at once
   would decrypt into one buffer. */
static SP_TLS char *sp_ssl_rdbuf;

/* The SSL_CTX ex_data index a context's verify_callback token is kept at
   (SSL_CTX_get_ex_new_index is libssl's own function in LibreSSL). */
static int sp_ssl_verify_idx = -1;
static int sp_ssl_verify_index(void) {
  int idx = SP_ATOMIC_LOAD(&sp_ssl_verify_idx, __ATOMIC_ACQUIRE);
  if (idx < 0) {
    int fresh = SSL_CTX_get_ex_new_index(0, NULL, NULL, NULL, NULL);
    int none = -1;
    if (SP_ATOMIC_CAS(&sp_ssl_verify_idx, &none, fresh, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) idx = fresh;
    else idx = SP_ATOMIC_LOAD(&sp_ssl_verify_idx, __ATOMIC_ACQUIRE);
  }
  return idx;
}

/* Give a slot back, whatever stage it reached. */
static void sp_ssl_release(int i) {
  sp_ssl_conn *c = &sp_ssl_tab[i];
  if (c->ssl) SSL_free(c->ssl);
  if (c->ctx) SSL_CTX_free(c->ctx);
  sp_ssl_vacate(c);
}

/* Everything a client connection needs EXCEPT the handshake: the slot, the
   context, the SSL object and the descriptor. Kept apart from the handshake,
   which Ruby drives one step at a time, so the verify and SNI setup has one
   place to live and no second copy for a security default to drift out of
   step with. Answers the slot index with the slot claimed, or -1 with the
   reason in sp_ssl_last_error.
   `cert_store` is an optional Ruby X509::Store object; if non-NIL, its
   native X509_STORE is referenced by the SSL_CTX (SSL_CTX_set1_cert_store, so the store stays the handle's and is reusable).
   `chain`, `curve` and `priv` are the client's own certificate and key, laid
   out as for a server (sp_ssl_use_chain below), and all three empty when the
   context has none; OpenSSL sends them only to a server that asks. */
static int sp_ssl_use_chain(SSL_CTX *ctx, const char *chain, const char *curve, const char *priv);

/* DTLS needs both the protocol and the event timer API (OpenSSL 3.2). */
#if OPENSSL_VERSION_NUMBER >= 0x30200000L && !defined(LIBRESSL_VERSION_NUMBER) && !defined(OPENSSL_NO_DTLS)
# define SP_SSL_DTLS 1
#endif

sp_int sp_ssl_dtls_version(void) {
#if defined(SP_SSL_DTLS) && defined(DTLS1_3_VERSION)
  return DTLS1_3_VERSION;
#elif defined(SP_SSL_DTLS)
  return DTLS1_2_VERSION;
#else
  return 0;
#endif
}

static SSL_CTX *sp_ssl_new_ctx(const SSL_METHOD *tls, sp_int dtls) {
  if (!dtls) return SSL_CTX_new(tls);
#ifdef SP_SSL_DTLS
  return SSL_CTX_new(DTLS_method());
#else
  return NULL;
#endif
}

/* SSLContext#tuning puts the family first: choose the method before
   applying the remaining settings to the new SSL_CTX. */
static int sp_ssl_dtls(const char *tuning) {
  return tuning && strncmp(tuning, "D:1\n", 4) == 0;
}

/* The protocol bounds SSLContext#min_version= and #max_version= set, 0 where
   the program set none. TLS 1.2 is the floor a TLS context without a minimum
   gets: 1.0 and 1.1 are withdrawn, and a server offering only those is not
   one to fall back to silently. A program that sets a lower minimum has
   asked for it, which is not silent. The bounds were checked when they were
   set (sp_ssl_proto_check), so this fails only as SSL_CTX_new could. */
static int sp_ssl_bounds(SSL_CTX *ctx, sp_int min, sp_int max, sp_int dtls) {
  /* DTLS has its own version space. Leave an unset DTLS minimum to libssl. */
  if (!min && !dtls) min = TLS1_2_VERSION;
  if (!SSL_CTX_set_min_proto_version(ctx, (int)min)) {
    sp_ssl_note("SSL_CTX_set_min_proto_version");
    return 0;
  }
  if (!SSL_CTX_set_max_proto_version(ctx, (int)max)) {
    sp_ssl_note("SSL_CTX_set_max_proto_version");
    return 0;
  }
  return 1;
}

/* min_version= and max_version='s check, made when they are called, as
   CRuby makes it on its context: 0 when OpenSSL takes both bounds, 1 when it
   refuses the minimum, 2 the maximum. The context is built and dropped, as
   sp_ssl_server_check's is. */
sp_int sp_ssl_proto_check(sp_int min, sp_int max, sp_int dtls) {
  SSL_CTX *ctx = sp_ssl_new_ctx(TLS_method(), dtls);
  sp_int r = 0;

  if (!ctx) return 1;
  if (!SSL_CTX_set_min_proto_version(ctx, (int)min)) r = 1;
  else if (!SSL_CTX_set_max_proto_version(ctx, (int)max)) r = 2;
  SSL_CTX_free(ctx);
  ERR_clear_error();
  return r;
}

typedef struct {
  void    (*fn)(int64_t, int64_t);
  int64_t   token;
  int64_t   slot;
} sp_ssl_verify_call;

static void sp_ssl_verify_trampoline(void *p) {
  sp_ssl_verify_call *a = (sp_ssl_verify_call *)p;
  a->fn(a->token, a->slot);
}

static int sp_ssl_verify_cb(int ok, X509_STORE_CTX *sctx) {
  SSL *ssl = X509_STORE_CTX_get_ex_data(sctx, SSL_get_ex_data_X509_STORE_CTX_idx());
  SSL_CTX *ctx = ssl ? SSL_get_SSL_CTX(ssl) : NULL;
  int64_t token = ctx ? (int64_t)(intptr_t)SSL_CTX_get_ex_data(ctx, sp_ssl_verify_index()) : 0;
  if (token == 0) return ok;
  void (*dispatcher)(int64_t, int64_t) = SP_ATOMIC_LOAD(&sp_ssl_verify_dispatcher, __ATOMIC_ACQUIRE);
  if (!dispatcher) {
    if (ok) X509_STORE_CTX_set_error(sctx, X509_V_ERR_CERT_REJECTED);
    return 0;
  }
  sp_ssl_vcall st = { sctx, ok, 0 };
  sp_ssl_verify_call call = { dispatcher, token, (int64_t)(intptr_t)&st };
  sp_exc_guard_state exit_state;
  memset(&exit_state, 0, sizeof exit_state);
  int exited = sp_exc_call_guarded(sp_ssl_verify_trampoline, &call, &exit_state);
  if (!exited && st.result) {
    if (X509_STORE_CTX_get_error(sctx) != X509_V_OK) X509_STORE_CTX_set_error(sctx, X509_V_OK);
    return 1;
  }
  if (ok) X509_STORE_CTX_set_error(sctx, X509_V_ERR_CERT_REJECTED);
  return 0;
}

#if defined(SP_SSL_DTLS) && !defined(OPENSSL_NO_SRTP)
# define SP_SSL_SRTP 1
#endif

sp_int sp_ssl_srtp_supported(void) {
#ifdef SP_SSL_SRTP
  return 1;
#else
  return 0;
#endif
}

static int sp_ssl_set_srtp(SSL_CTX *ctx, const char *profiles) {
#ifdef SP_SSL_SRTP
  /* Unlike most SSL setters, this one returns zero on success. */
  if (SSL_CTX_set_tlsext_use_srtp(ctx, profiles) == 0) return 1;
#endif
  sp_ssl_note("SSL_CTX_set_tlsext_use_srtp");
  return 0;
}

sp_int sp_ssl_srtp_check(const char *profiles) {
  ERR_clear_error();
  SSL_CTX *ctx = sp_ssl_new_ctx(TLS_method(), 1);
  if (!ctx) { sp_ssl_note("SSL_CTX_new"); return 0; }
  int ok = sp_ssl_set_srtp(ctx, profiles);
  SSL_CTX_free(ctx);
  return ok;
}

const char *sp_ssl_srtp_profile(sp_int h) {
#ifdef SP_SSL_SRTP
  sp_ssl_conn *c = sp_ssl_at(h);
  const SRTP_PROTECTION_PROFILE *p = c ? SSL_get_selected_srtp_profile(c->ssl) : NULL;
  if (p) return sp_str_dup_external(p->name);
#endif
  return sp_str_dup_external("");
}

static int sp_ssl_tune(SSL_CTX *ctx, const char *tuning, char **file, char **path) {
  *file = NULL;
  *path = NULL;
  if (!tuning) return 1;
  size_t n = sp_str_byte_len(tuning);
  const char *p = tuning, *end = tuning + n;
  int ok = 1;
  while (ok && p < end) {
    const char *e = memchr(p, '\n', (size_t)(end - p));
    if (!e) e = end;
    size_t len = (size_t)(e - p);
    if (len >= 2 && p[1] == ':') {
      char *val = malloc(len - 1);
      if (!val) { sp_ssl_note("out of memory"); ok = 0; break; }
      memcpy(val, p + 2, len - 2);
      val[len - 2] = 0;
      switch (p[0]) {
        case 's': {
          char *list = sp_ssl_unhex(val, NULL);
          if (!list) { sp_ssl_note("SRTP profile list"); ok = 0; }
          else ok = sp_ssl_set_srtp(ctx, list);
          free(list);
          break;
        }
        case 'c': {
          char *list = sp_ssl_unhex(val, NULL);
          if (!list || !SSL_CTX_set_cipher_list(ctx, list)) { sp_ssl_note("SSL_CTX_set_cipher_list"); ok = 0; }
          free(list);
          break;
        }
        case 'o':
          SSL_CTX_clear_options(ctx, SSL_CTX_get_options(ctx));
          SSL_CTX_set_options(ctx, (uint64_t)strtoull(val, NULL, 10));
          break;
        case 't': SSL_CTX_set_timeout(ctx, strtol(val, NULL, 10)); break;
        case 'd': SSL_CTX_set_verify_depth(ctx, (int)strtol(val, NULL, 10)); break;
        case 'v': SSL_CTX_set_ex_data(ctx, sp_ssl_verify_index(), (void *)(intptr_t)strtoll(val, NULL, 10)); break;
        case 'm': SSL_CTX_set_session_cache_mode(ctx, strtol(val, NULL, 10)); break;
        case 'f': free(*file); *file = sp_ssl_unhex(val, NULL); break;
        case 'p': free(*path); *path = sp_ssl_unhex(val, NULL); break;
        case 'i': {
          size_t m = 0;
          char *id = sp_ssl_unhex(val, &m);
          if (!id || m > SSL_MAX_SID_CTX_LENGTH ||
              !SSL_CTX_set_session_id_context(ctx, (const unsigned char *)id, (unsigned int)m)) {
            sp_ssl_note("SSL_CTX_set_session_id_context");
            ok = 0;
          }
          free(id);
          break;
        }
      }
      free(val);
    }
    p = e + 1;
  }
  if (!ok) { free(*file); free(*path); *file = NULL; *path = NULL; }
  return ok;
}

static int sp_ssl_load_locations(SSL_CTX *ctx, char *file, char *path) {
  int ok = 1;
  if (file || path) {
    if (!SSL_CTX_load_verify_locations(ctx, file && *file ? file : NULL, path && *path ? path : NULL)) {
      sp_ssl_note("SSL_CTX_load_verify_locations");
      ok = 0;
    }
  }
  free(file);
  free(path);
  return ok;
}

/* ciphers=: the cipher list a text names, one cipher a line as
   "name\tversion\tbits\talg_bits" in the order OpenSSL enables them, or ""
   with the reason in last_error when the list matches no cipher. A NULL or
   empty text answers the default list. */
const char *sp_ssl_cipher_list(const char *spec) {
  sp_ssl_errbuf[0] = 0;
  SSL_CTX *ctx = SSL_CTX_new(TLS_method());
  if (!ctx) { sp_ssl_note("SSL_CTX_new"); return sp_str_dup_external(""); }
  if (spec && sp_str_byte_len(spec) > 0 && !SSL_CTX_set_cipher_list(ctx, spec)) {
    sp_ssl_note("SSL_CTX_set_cipher_list");
    SSL_CTX_free(ctx);
    return sp_str_dup_external("");
  }
  SSL *ssl = SSL_new(ctx);
  STACK_OF(SSL_CIPHER) *list = ssl ? SSL_get_ciphers(ssl) : NULL;
  size_t cap = 256, len = 0;
  char *out = malloc(cap);
  if (out) out[0] = 0;
  for (int i = 0; out && list && i < sk_SSL_CIPHER_num(list); i++) {
    const SSL_CIPHER *ci = sk_SSL_CIPHER_value(list, i);
    int alg = 0, bits = SSL_CIPHER_get_bits(ci, &alg);
    char line[200];
    int w = snprintf(line, sizeof line, "%s\t%s\t%d\t%d\n", SSL_CIPHER_get_name(ci), SSL_CIPHER_get_version(ci), bits, alg);
    if (len + (size_t)w + 1 > cap) { cap = (len + (size_t)w + 1) * 2; out = realloc(out, cap); if (!out) break; }
    memcpy(out + len, line, (size_t)w + 1);
    len += (size_t)w;
  }
  const char *r = sp_str_dup_external(out ? out : "");
  free(out);
  if (ssl) SSL_free(ssl);
  SSL_CTX_free(ctx);
  ERR_clear_error();
  return r;
}

/* The values a context reads before the program sets them, and the option
   constants, from the library it runs on: 0 the options of a new context, 1
   the session cache mode of one, 2 SSL_OP_ALL, 3 OP_NO_COMPRESSION, 4
   OP_NO_TICKET, 5 OP_NO_SSLv2, 6 OP_NO_SSLv3, 7 OP_NO_TLSv1, 8 OP_NO_TLSv1_1,
   9 OP_NO_TLSv1_2, 10 OP_NO_TLSv1_3, 11 OP_CIPHER_SERVER_PREFERENCE, 12
   OP_NO_RENEGOTIATION. */
/* A context's defaults as the library makes them: 0 its options, 1 its
   session cache mode. (The SSL_OP_ constants are sp_ssl_ctx_value's, in
   sp_openssl.c: they are the header's numbers and need no libssl.) */
sp_int sp_ssl_ctx_default(sp_int what) {
  sp_int r = 0;
  SSL_CTX *ctx = SSL_CTX_new(TLS_method());
  if (!ctx) return 0;
  if (what == 0) r = (sp_int)SSL_CTX_get_options(ctx);
  else if (what == 1) r = (sp_int)SSL_CTX_get_session_cache_mode(ctx);
  SSL_CTX_free(ctx);
  return r;
}

typedef struct {
  void (*fn)(int64_t, int64_t);
  int64_t token;
  int64_t slot;
} sp_ssl_dispatch_arg;

static void sp_ssl_dispatch_trampoline(void *p) {
  sp_ssl_dispatch_arg *a = (sp_ssl_dispatch_arg *)p;
  a->fn(a->token, a->slot);
}

/* One Ruby nonblocking call per BIO operation, including each DTLS
   datagram. The callback sees a slot number. Only C sees the pointers,
   which belong to libssl and expire as soon as the callback returns. */
typedef struct {
  sp_ssl_conn *conn;
  int64_t token;
  const char *out;
  char *in;
  int len, result, eof;
} sp_ssl_transport;

static void (*sp_ssl_io_dispatcher)(int64_t, int64_t);

void sp_ssl_set_io_dispatcher(void (*f)(int64_t, int64_t)) {
  SP_ATOMIC_STORE(&sp_ssl_io_dispatcher, f, __ATOMIC_RELEASE);
}

static sp_ssl_transport *sp_ssl_io_at(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  if (!c || c->fd >= 0 || !c->in_handshake || c->close_deferred) return NULL;
  return BIO_get_data(SSL_get_rbio(c->ssl));
}

/* A positive length asks Ruby to read, a negative one to write. */
sp_int sp_ssl_io_size(sp_int h) {
  sp_ssl_transport *t = sp_ssl_io_at(h);
  return !t ? 0 : t->out ? -t->len : t->len;
}

const char *sp_ssl_io_bytes(sp_int h) {
  sp_ssl_transport *t = sp_ssl_io_at(h);
  sp_ffi_bin_len = t && t->out ? t->len : 0;
  return t && t->out ? t->out : "";
}

/* -1 and -2 are the two retry directions. A nil read answers EOF. */
void sp_ssl_io_result(sp_int h, sp_int result, const char *bytes) {
  sp_ssl_transport *t = sp_ssl_io_at(h);
  if (!t || result < -2 || result > t->len) return;
  if (t->in && result > 0) {
    if (!bytes || sp_str_byte_len(bytes) != (size_t)result) return;
    memcpy(t->in, bytes, (size_t)result);
  }
  t->result = (int)result;
}

static int sp_ssl_bio_call(BIO *bio, const char *out, char *in, int len) {
  BIO_clear_retry_flags(bio);
  if (len <= 0) return 0;
  sp_ssl_transport *t = BIO_get_data(bio);
  sp_ssl_conn *c = t->conn;
  void (*fn)(int64_t, int64_t) = SP_ATOMIC_LOAD(&sp_ssl_io_dispatcher, __ATOMIC_ACQUIRE);
  if (!c || !fn || c->close_deferred || c->alpn_exit.has_exit) return -1;
  t->out = out;
  t->in = in;
  t->len = len;
  t->result = -3;
  sp_ssl_dispatch_arg call = { fn, t->token, (int64_t)(c - sp_ssl_tab) };
  int exited = sp_exc_call_guarded(sp_ssl_dispatch_trampoline, &call, &c->alpn_exit);
  t->out = NULL;
  t->in = NULL;
  t->len = 0;
  if (exited || c->close_deferred) return -1;
  if (t->result == -1) BIO_set_retry_read(bio);
  if (t->result == -2) BIO_set_retry_write(bio);
  if (in && t->result == 0) t->eof = 1;
  return t->result < 0 ? -1 : t->result;
}

static int sp_ssl_bio_read(BIO *bio, char *data, int len) {
  return sp_ssl_bio_call(bio, NULL, data, len);
}

static int sp_ssl_bio_write(BIO *bio, const char *data, int len) {
  return sp_ssl_bio_call(bio, data, NULL, len);
}

static long sp_ssl_bio_ctrl(BIO *bio, int cmd, long n, void *p) {
  sp_ssl_transport *t = BIO_get_data(bio);
  if (cmd == BIO_CTRL_EOF) return t && t->eof;
  return cmd == BIO_CTRL_FLUSH;
}

static int sp_ssl_bio_destroy(BIO *bio) {
  free(BIO_get_data(bio));
  return 1;
}

static BIO_METHOD *sp_ssl_io_method(void) {
  static BIO_METHOD *method;
  BIO_METHOD *m = SP_ATOMIC_LOAD(&method, __ATOMIC_ACQUIRE);
  if (m) return m;
  BIO_METHOD *fresh = BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "Ruby IO");
  if (!fresh) return NULL;
  if (!BIO_meth_set_read(fresh, sp_ssl_bio_read) ||
      !BIO_meth_set_write(fresh, sp_ssl_bio_write) ||
      !BIO_meth_set_ctrl(fresh, sp_ssl_bio_ctrl) ||
      !BIO_meth_set_destroy(fresh, sp_ssl_bio_destroy)) {
    BIO_meth_free(fresh);
    return NULL;
  }
  if (SP_ATOMIC_CAS(&method, &m, fresh, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return fresh;
  BIO_meth_free(fresh);
  return m;
}

/* A real IO passes its descriptor. Other transports pass the negative
   of their registry token and never enter fcntl or SSL_set_fd. */
static int sp_ssl_attach_io(SSL *ssl, sp_int fd) {
  if (fd >= 0) {
    if (SSL_set_fd(ssl, (int)fd)) return 1;
    sp_ssl_note("SSL_set_fd");
    return 0;
  }
  BIO_METHOD *method = sp_ssl_io_method();
  BIO *bio = method ? BIO_new(method) : NULL;
  if (!bio) { sp_ssl_note("BIO_new"); return 0; }
  sp_ssl_transport *t = calloc(1, sizeof(*t));
  if (!t) { BIO_free(bio); sp_ssl_note("out of memory"); return 0; }
  t->token = -(int64_t)fd;
  BIO_set_data(bio, t);
  BIO_set_init(bio, 1);
  SSL_set_bio(ssl, bio, bio);
  return 1;
}

static void sp_ssl_set_transport(sp_ssl_conn *c, sp_int fd) {
  c->fd = fd >= 0 ? (int)fd : -1;
  c->nonblock = fd < 0;
  if (fd < 0) {
    sp_ssl_transport *t = BIO_get_data(SSL_get_rbio(c->ssl));
    t->conn = c;
  }
}

static int sp_ssl_apply_mtu(SSL *ssl, sp_int mtu) {
#ifdef SP_SSL_DTLS
  if (SSL_set_mtu(ssl, (long)mtu)) return 1;
#endif
  sp_ssl_note("SSL_set_mtu");
  return 0;
}

/* Before connect or accept the socket has no SSL yet. Ask the linked
   library to validate the value now, then apply it to the real SSL before
   the first handshake step. A later assignment updates that SSL directly. */
sp_int sp_ssl_set_mtu(sp_int h, sp_int mtu) {
  ERR_clear_error();
  if (h >= 0) {
    sp_ssl_conn *c = sp_ssl_at(h);
    return c && !c->in_handshake && sp_ssl_apply_mtu(c->ssl, mtu);
  }
  SSL_CTX *ctx = sp_ssl_new_ctx(TLS_method(), 1);
  if (!ctx) { sp_ssl_note("SSL_CTX_new"); return 0; }
  SSL *ssl = SSL_new(ctx);
  SSL_CTX_free(ctx);
  if (!ssl) { sp_ssl_note("SSL_new"); return 0; }
  int ok = sp_ssl_apply_mtu(ssl, mtu);
  SSL_free(ssl);
  return ok;
}

static int sp_ssl_setup(sp_int fd, const char *sni, const char *verify_host, sp_int verify, sp_int verify_hostname,
                        sp_RbVal cert_store, const char *chain, const char *curve, const char *priv,
                        sp_int min, sp_int max, const char *alpn_protos, sp_int mtu, const char *tuning) {
  sp_ssl_errbuf[0] = 0;

  int dtls = sp_ssl_dtls(tuning);
  SSL_CTX *ctx = sp_ssl_new_ctx(TLS_client_method(), dtls);
  if (!ctx) { sp_ssl_note("SSL_CTX_new"); return -1; }
  if (!sp_ssl_bounds(ctx, min, max, dtls)) { SSL_CTX_free(ctx); return -1; }
  char *ca_file = NULL, *ca_path = NULL;
  if (!sp_ssl_tune(ctx, tuning, &ca_file, &ca_path)) { SSL_CTX_free(ctx); return -1; }
  int own_ca = ca_file || ca_path;
  size_t alpn_len = alpn_protos ? sp_str_byte_len(alpn_protos) : 0;
  if (alpn_len > 0) {
    if (alpn_len > UINT_MAX ||
        SSL_CTX_set_alpn_protos(ctx, (const unsigned char *)alpn_protos, (unsigned int)alpn_len) != 0) {
      sp_ssl_note("SSL_CTX_set_alpn_protos");
      free(ca_file);
      free(ca_path);
      SSL_CTX_free(ctx);
      return -1;
    }
  }
  /* A write that had to wait is retried from Ruby with the same bytes, and
     nothing promises they are at the same address; OpenSSL refuses a retry
     from a moved buffer unless this is set. */
  SSL_CTX_set_mode(ctx, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);

  X509_STORE *custom_store = NULL;
  if (cert_store.tag != SP_TAG_NIL) {
    sp_X509_Store *store = (sp_X509_Store *)cert_store.v.p;
    if (store && store->store) custom_store = store->store;
  }

  if (verify) {
    if (!custom_store && !own_ca) {
      /* The trust anchors are the operating system's. Nothing is bundled here,
         so a CA the OS stops trusting stops being trusted with it. */
      X509_STORE *def = sp_ssl_default_store();
      if (def) {
        SSL_CTX_set1_cert_store(ctx, def);
        X509_STORE_free(def);
      } else if (!SSL_CTX_set_default_verify_paths(ctx)) {
        sp_ssl_note("no system trust store");
        SSL_CTX_free(ctx);
        return -1;
      }
    }
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, sp_ssl_verify_cb);
  } else {
    SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, NULL);
  }

  /* Apply custom cert store if provided (Ruby X509::Store object) */
  if (custom_store) {
    /* SSL_CTX_set1_cert_store increments the reference count,
     * so the caller (SSLContext#cert_store) retains ownership and
     * remains reusable. */
    SSL_CTX_set1_cert_store(ctx, custom_store);
  }
  /* ca_file and ca_path are loaded into the store the context ends up with,
     a custom store included, as CRuby loads them */
  if (!sp_ssl_load_locations(ctx, ca_file, ca_path)) { SSL_CTX_free(ctx); return -1; }
  if (!sp_ssl_use_chain(ctx, chain, curve, priv)) { SSL_CTX_free(ctx); return -1; }

  SSL *ssl = SSL_new(ctx);
  if (!ssl) { sp_ssl_note("SSL_new"); SSL_CTX_free(ctx); return -1; }
  /* The handshake step is SSL_do_handshake, which a server's connection
     shares; this is what makes it a client's. */
  SSL_set_connect_state(ssl);
  size_t sni_len = sni ? sp_str_byte_len(sni) : 0;
  if (sni_len > 0) {
    if (memchr(sni, '\0', sni_len) != NULL) {
      sp_ssl_note("hostname contains null byte");
      SSL_free(ssl); SSL_CTX_free(ctx);
      return -1;
    }
    if (!SSL_set_tlsext_host_name(ssl, sni)) {
      sp_ssl_note("SSL_set_tlsext_host_name");
      SSL_free(ssl); SSL_CTX_free(ctx);
      return -1;
    }
  }
  size_t vlen = verify_host ? sp_str_byte_len(verify_host) : 0;
  if (verify && verify_hostname && vlen > 0) {
    if (memchr(verify_host, '\0', vlen) != NULL) {
      sp_ssl_note("hostname contains null byte");
      SSL_free(ssl); SSL_CTX_free(ctx);
      return -1;
    }
    /* Without this the chain validates and the NAME does not, which is the
       classic way to have TLS and no security. */
    SSL_set_hostflags(ssl, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
    if (!SSL_set1_host(ssl, verify_host)) {
      sp_ssl_note("SSL_set1_host");
      SSL_free(ssl); SSL_CTX_free(ctx);
      return -1;
    }
    SSL_CTX_set_cert_verify_callback(ctx, sp_ssl_verify_chain, NULL);
  }
  if (!sp_ssl_attach_io(ssl, fd)) {
    SSL_free(ssl); SSL_CTX_free(ctx);
    return -1;
  }
  if (mtu && !sp_ssl_apply_mtu(ssl, mtu)) {
    SSL_free(ssl); SSL_CTX_free(ctx);
    return -1;
  }
  /* The slot is claimed last, once there is a connection to put in it, so
     no failure above has one to give back. */
  int i = sp_ssl_slot();
  if (i < 0) {
    sp_ssl_note("too many TLS connections");
    SSL_free(ssl); SSL_CTX_free(ctx);
    return -1;
  }
  sp_ssl_tab[i].ssl = ssl;
  sp_ssl_tab[i].ctx = ctx;
  sp_ssl_set_transport(&sp_ssl_tab[i], fd);
  sp_ssl_tab[i].alpn_in = NULL;
  sp_ssl_tab[i].alpn_in_len = 0;
  sp_ssl_tab[i].alpn_selected_len = 0;
  sp_ssl_tab[i].alpn_status = 1;
  sp_ssl_tab[i].sni_name = NULL;
  sp_ssl_tab[i].sni_status = 1;
  sp_ssl_tab[i].in_handshake = 0;
  sp_ssl_tab[i].close_deferred = 0;
  memset(&sp_ssl_tab[i].alpn_exit, 0, sizeof sp_ssl_tab[i].alpn_exit);
  SP_ATOMIC_STORE(&sp_ssl_tab[i].in_use, 1, __ATOMIC_RELEASE);
  return i;
}

/* Finish a callback-capable OpenSSL call (SSL_do_handshake, SSL_read,
   SSL_write): reset sp_ssl_want_state (a callback may have made non-blocking
   calls on another SSLSocket), replay any non-local Ruby exit captured across
   OpenSSL frames, and complete any deferred close/discard. Returns 1 when the
   slot was released via deferred close (caller must not touch c again), 0
   otherwise. */
static int sp_ssl_cb_leave(sp_ssl_conn *c) {
  c->in_handshake--;
  sp_ssl_want_state = 0;
  if (c->alpn_exit.has_exit) {
    sp_exc_guard_state ex = c->alpn_exit;
    sp_ssl_release((int)(c - sp_ssl_tab));
    ERR_clear_error();
    sp_ssl_want_state = 4;
    sp_ssl_note("TLS handshake aborted");
    sp_exc_replay(&ex);
  }
  if (c->close_deferred) {
    sp_ssl_release((int)(c - sp_ssl_tab));
    ERR_clear_error();
    sp_ssl_want_state = 4;
    sp_ssl_note("closed TLS connection");
    return 1;
  }
  return 0;
}

/* Returns 1 if the slot was released via a deferred close during the handshake
   (caller must not reuse slot index i), 0 otherwise. */
static int sp_ssl_handshake_step(sp_ssl_conn *c) {
  if (c->in_handshake) {
    sp_ssl_want_state = 4;
    sp_ssl_note("re-entrant TLS handshake");
    return 0;
  }
  sp_ssl_errbuf[0] = 0;
  sp_ssl_want_state = 0;
  c->alpn_exit.has_exit = 0;
  c->in_handshake++;
  int r = SSL_do_handshake(c->ssl);
  if (sp_ssl_cb_leave(c)) return 1;
  if (r == 1) return 0;
  switch (SSL_get_error(c->ssl, r)) {
    case SSL_ERROR_WANT_READ:  sp_ssl_want_state = 1; break;
    case SSL_ERROR_WANT_WRITE: sp_ssl_want_state = 2; break;
    default:                   sp_ssl_want_state = 4;
                               sp_ssl_note("TLS handshake failed"); break;
  }
  return 0;
}

static void sp_ssl_io_want(sp_ssl_conn *c, int ret, const char *what) {
  switch (SSL_get_error(c->ssl, ret)) {
    case SSL_ERROR_WANT_READ:   sp_ssl_want_state = 1; break;
    case SSL_ERROR_WANT_WRITE:  sp_ssl_want_state = 2; break;
    case SSL_ERROR_ZERO_RETURN: sp_ssl_want_state = 3; break;
    default:                    sp_ssl_want_state = 4; sp_ssl_note(what); break;
  }
}

sp_int sp_ssl_connect_nb(sp_int fd, const char *sni, const char *verify_host, sp_int verify, sp_int verify_hostname,
                         sp_RbVal cert_store, const char *chain, const char *curve, const char *priv,
                         sp_int min, sp_int max, const char *alpn_protos, sp_int mtu, const char *tuning) {
  int i = sp_ssl_setup(fd, sni, verify_host, verify, verify_hostname, cert_store, chain, curve, priv, min, max, alpn_protos, mtu, tuning);
  if (i < 0) { sp_ssl_want_state = 4; return -1; }
  sp_ssl_conn *c = &sp_ssl_tab[i];
  sp_ssl_arm_nonblock(c);
  if (sp_ssl_handshake_step(c)) return -1;
  return i;
}

/* Resume a handshake begun by sp_ssl_connect_nb or sp_ssl_accept_nb. 1 when
   it is done, 0 when it is not, with sp_ssl_want carrying which of the two
   waits, or the failure. */
sp_int sp_ssl_handshake_cont(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  if (!c) { sp_ssl_want_state = 4; sp_ssl_note("closed TLS connection"); return 0; }
  sp_ssl_handshake_step(c);
  return sp_ssl_want_state == 0 ? 1 : 0;
}

/* Up to `maxlen` bytes without blocking. The fd must already be non-blocking;
   this does not set it, because the descriptor belongs to the caller's IO.
   Answers "" whenever it did not read, with the reason in sp_ssl_want. */
const char *sp_ssl_read_nb(sp_int h, sp_int maxlen) {
  sp_ssl_conn *c = sp_ssl_at(h);
  sp_ssl_want_state = 0;
  if (!c || c->in_handshake || c->close_deferred) {
    sp_ssl_want_state = 4;
    sp_ssl_note(c && c->in_handshake ? "TLS handshake in progress" : "closed TLS connection");
    return sp_str_dup_external("");
  }
  if (!sp_ssl_rdbuf && !(sp_ssl_rdbuf = (char *)malloc(SP_SSL_BUF))) {
    sp_ssl_want_state = 4;
    return sp_str_dup_external("");
  }
  if (maxlen <= 0 || maxlen >= SP_SSL_BUF) maxlen = SP_SSL_BUF - 1;
  sp_ssl_errbuf[0] = 0;
  /* CRuby's sysread_nonblock arms O_NONBLOCK on the descriptor itself rather
     than making the caller do it (rb_io_set_nonblock), so this does too --
     once, on the first non-blocking read, and never back off again, which is
     also what CRuby leaves behind. */
  sp_ssl_arm_nonblock(c);
  /* Bytes already decrypted answer immediately: the descriptor can be quiet
     while a whole record sits in the record layer, so asking the fd first
     would park a caller that already has data. */
  c->alpn_exit.has_exit = 0;
  c->in_handshake++;
  int n = SSL_read(c->ssl, sp_ssl_rdbuf, (int)maxlen);
  if (sp_ssl_cb_leave(c)) return sp_str_dup_external("");
  if (n > 0) {
    char *out = sp_str_alloc((size_t)n);
    memcpy(out, sp_ssl_rdbuf, (size_t)n);
    out[n] = 0;
    sp_str_set_len(out, (size_t)n);
    /* Bytes off the wire, as IO#sysread's: a String that read as UTF-8 made the
       buffer behind #read and #readpartial cut by characters, not bytes. */
    sp_str_mark_binary(out);
    return out;
  }
  sp_ssl_io_want(c, n, "SSL_read");
  return sp_str_dup_external("");
}

/* One record-layer write that never blocks, the mirror of sp_ssl_read_nb: the
   reason for writing nothing rides in sp_ssl_want, because a TLS write can
   need the socket to become READABLE first -- the peer's side of a
   renegotiation -- and a caller waiting on the wrong direction waits forever.
   Answers the byte count, or 0 with the reason set. */
sp_int sp_ssl_write_nb(sp_int h, const char *data, sp_int n) {
  SP_GC_ROOT_STR(data);
  sp_ssl_conn *c = sp_ssl_at(h);
  sp_ssl_want_state = 0;
  if (!c || c->in_handshake || c->close_deferred) {
    sp_ssl_want_state = 4;
    sp_ssl_note(c && c->in_handshake ? "TLS handshake in progress" : "closed TLS connection");
    return 0;
  }
  if (n <= 0) return 0;
  sp_ssl_arm_nonblock(c);
  sp_ssl_errbuf[0] = 0;
  c->alpn_exit.has_exit = 0;
  c->in_handshake++;
  int w = SSL_write(c->ssl, data, (int)n);
  if (sp_ssl_cb_leave(c)) return 0;
  if (w > 0) return w;
  sp_ssl_io_want(c, w, "SSL_write");
  return 0;
}

/* A negative interval means no timer. Zero means the event is due now. */
double sp_ssl_event_timeout(sp_int h) {
#ifdef SP_SSL_DTLS
  sp_ssl_conn *c = sp_ssl_at(h);
  struct timeval tv;
  int infinite;
  if (!c || c->in_handshake || !SSL_get_event_timeout(c->ssl, &tv, &infinite))
    sp_raise_cls("OpenSSL::SSL::SSLError", "SSL_get_event_timeout");
  if (!infinite) return (double)tv.tv_sec + (double)tv.tv_usec / 1000000.0;
#endif
  return -1.0;
}

sp_int sp_ssl_handle_events(sp_int h) {
#ifdef SP_SSL_DTLS
  sp_ssl_conn *c = sp_ssl_at(h);
  ERR_clear_error();
  if (c && !c->in_handshake) {
    c->in_handshake++;
    int ok = SSL_handle_events(c->ssl);
    if (sp_ssl_cb_leave(c)) return 0;
    if (ok) return 1;
  }
  sp_ssl_note("SSL_handle_events");
#endif
  return 0;
}

/* Bytes already decrypted and waiting in the record layer. An event loop that
   selects on the fd alone will miss these: a whole record can arrive in one
   read, leaving the descriptor quiet while the application still has data. */
sp_int sp_ssl_pending(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  return c ? (sp_int)SSL_pending(c->ssl) : 0;
}

/* The peer's certificate subject, for a caller that wants to report it.
   "" when there is none. */
const char *sp_ssl_peer_subject(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  if (!c) return sp_str_dup_external("");
  X509 *cert = SP_SSL_PEER_CERT(c->ssl);
  if (!cert) return sp_str_dup_external("");
  char buf[512];
  X509_NAME_oneline(X509_get_subject_name(cert), buf, (int)sizeof buf);
  X509_free(cert);
  return sp_str_dup_external(buf);
}

/* SSLSocket#peer_cert: the peer's leaf certificate as its DER, which Ruby
   makes an X509::Certificate of, as it makes one of any DER. "" when the
   peer sent none -- a client a server did not ask, or no handshake yet --
   and SSLSocket#peer_cert answers nil for that, as CRuby's does. */
static SP_TLS sp_x509_out sp_ssl_peer_out;

/* SSLSocket#post_connection_check: does the peer's certificate name `host`, an
   address or a DNS name? 0 also where the peer sent none. */
sp_int sp_ssl_check_host(sp_int h, const char *host) {
  sp_ssl_conn *c = sp_ssl_at(h);
  size_t len = host ? sp_str_byte_len(host) : 0;
  X509 *cert;
  int ok;
  /* (a leading "." reads as any subdomain to X509_check_host) */
  if (!c || len == 0 || host[0] == '.' || memchr(host, '\0', len) != NULL || !(cert = SP_SSL_PEER_CERT(c->ssl))) return 0;
  ok = X509_check_ip_asc(cert, host, 0) == 1 ||
       X509_check_host(cert, host, len, sp_ssl_host_flags(cert), NULL) == 1;
  X509_free(cert);
  return ok;
}

const char *sp_ssl_peer_cert(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  X509 *cert;
  size_t at = 0;
  int ok;

  sp_ffi_bin_len = 0;
  if (!c || !(cert = SP_SSL_PEER_CERT(c->ssl))) return "";
  ok = sp_x509_append(&sp_ssl_peer_out, &at, cert);
  X509_free(cert);
  if (!ok) return sp_x509_fail("i2d_X509");
  sp_ffi_bin_len = (int)at - 4;
  return sp_ssl_peer_out.p + 4;
}

/* SSLSocket#export_keying_material: `length` bytes both ends of the
   connection derive alike from the label and the context, the RFC 5705
   exporter (RFC 8446 7.5 under TLS 1.3), which DTLS-SRTP and channel
   binding take their keys from. `use_context` is 0 for no context at all,
   which TLS 1.2 tells apart from an empty one.
   Answers 0x01 || the bytes, or "" with the reason in sp_ssl_last_error: a
   zero-length export is a legitimate answer, so the status rides in the
   answer itself, as sp_aes_gcm_decrypt's does. */
const char *sp_ssl_export_keying_material(sp_int h, const char *label, sp_int length,
                                          const char *context, sp_int use_context) {
  SP_GC_ROOT_STR(label);
  SP_GC_ROOT_STR(context);
  sp_ssl_conn *c = sp_ssl_at(h);
  char *out;

  sp_ssl_errbuf[0] = 0;
  if (!c || length < 0 || (size_t)length > (size_t)INT_MAX - 2) {
    sp_ssl_note("SSL_export_keying_material");
    return sp_str_from_bytes("", 0);
  }
  out = sp_str_alloc((size_t)length + 1);
  out[0] = 1;
  if (SSL_export_keying_material(c->ssl, (unsigned char *)out + 1, (size_t)length,
                                 label, sp_str_byte_len(label),
                                 (const unsigned char *)context, sp_str_byte_len(context),
                                 use_context ? 1 : 0) != 1) {
    sp_ssl_note("SSL_export_keying_material");
    return sp_str_from_bytes("", 0);
  }
  out[length + 1] = 0;
  sp_str_set_len(out, (size_t)length + 1);
  return sp_str_as_binary(out);
}

const char *sp_ssl_version(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  return sp_str_dup_external(c ? SSL_get_version(c->ssl) : "");
}

const char *sp_ssl_cipher(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  const SSL_CIPHER *ci = c ? SSL_get_current_cipher(c->ssl) : NULL;
  return sp_str_dup_external(ci ? SSL_CIPHER_get_name(ci) : "");
}

/* Send close_notify and release the slot. An unfinished handshake has no
   session to close, and SSL_shutdown on one queues an error that the next
   read on this thread would report as its own. The fd is NOT closed:
   Ruby's IO owns it and will close it itself, and closing it here would
   pull the descriptor out from under a still-live IO object. */
sp_int sp_ssl_close(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  if (!c) return -1;
  if (c->in_handshake) {
    c->close_deferred = 1;
    return 0;
  }
  if (!SSL_in_init(c->ssl)) {
    c->in_handshake++;
    SSL_shutdown(c->ssl);
    if (sp_ssl_cb_leave(c)) return 0;
  }
  SSL_free(c->ssl);
  SSL_CTX_free(c->ctx);
  sp_ssl_vacate(c);
  ERR_clear_error();
  return 0;
}

/* Release a connection whose handshake failed. No close_notify: OpenSSL
   says SSL_shutdown must not follow a fatal error, and there is no session
   to close. The error queue goes with it, so the next call's reason is its
   own. */
sp_int sp_ssl_discard(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  if (!c) return -1;
  if (c->in_handshake) {
    c->close_deferred = 1;
    return 0;
  }
  sp_ssl_release((int)h);
  ERR_clear_error();
  return 0;
}

/* A context's own certificates and key, a server's or a client's: the
   certificate before the key, so SSL_CTX_use_PrivateKey is the call that
   finds a key that is not the certificate's, with CRuby's reason for it.
   Empty is no certificate. Answers 1, or 0 with the reason in
   sp_ssl_last_error. */
static int sp_ssl_use_chain(SSL_CTX *ctx, const char *chain, const char *curve, const char *priv) {
  size_t len = sp_str_byte_len(chain), at = 0;

  while (at < len) {
    const unsigned char *p = (const unsigned char *)chain + at, *der = p + 4;
    size_t n;
    X509 *x = NULL;
    int ok;

    if (len - at < 4) break;
    n = ((size_t)p[0] << 24) | ((size_t)p[1] << 16) | ((size_t)p[2] << 8) | p[3];
    if (n > len - at - 4 || n > (size_t)INT_MAX || !(x = d2i_X509(NULL, &der, (long)n))) {
      sp_ssl_note("certificate");
      return 0;
    }
    if (at == 0) {
      ok = SSL_CTX_use_certificate(ctx, x);      /* takes its own reference */
      X509_free(x);
      if (ok && (curve[0] || sp_str_byte_len(priv))) {
        EVP_PKEY *k = curve[0] ? sp_ec_evp_private(curve, priv) : sp_rsa_evp_private(priv);
        ok = k && SSL_CTX_use_PrivateKey(ctx, k);
        EVP_PKEY_free(k);
        if (!ok) { sp_ssl_note("SSL_CTX_use_PrivateKey"); return 0; }
        /* A key of another kind than the certificate's goes into a slot of
           its own rather than failing, and this is the call that finds it:
           the slot the key went into has no certificate. */
        if (!SSL_CTX_check_private_key(ctx)) { sp_ssl_note("SSL_CTX_check_private_key"); return 0; }
      }
    }
    else {
      ok = SSL_CTX_add_extra_chain_cert(ctx, x);  /* owns x once it succeeds */
      if (!ok) X509_free(x);
    }
    if (!ok) { sp_ssl_note("SSL_CTX_use_certificate"); return 0; }
    at += 4 + n;
  }
  if (at != len) { sp_ssl_note("certificate"); return 0; }
  return 1;
}

/* Answers the context, or NULL with the reason in sp_ssl_last_error. It asks
   for no client certificate; sp_ssl_accept_nb sets what verify_mode says. */
static SSL_CTX *sp_ssl_server_ctx(const char *chain, const char *curve, const char *priv, sp_int dtls) {
  SSL_CTX *ctx = sp_ssl_new_ctx(TLS_server_method(), dtls);

  if (!ctx) { sp_ssl_note("SSL_CTX_new"); return NULL; }
  SSL_CTX_set_mode(ctx, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
  SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, NULL);
  if (!sp_ssl_use_chain(ctx, chain, curve, priv)) { SSL_CTX_free(ctx); return NULL; }
  return ctx;
}

static int sp_ssl_alpn_select_cb(SSL *ssl,
                                 const unsigned char **out, unsigned char *outlen,
                                 const unsigned char *in, unsigned int inlen,
                                 void *arg) {
  sp_ssl_conn *c = (sp_ssl_conn *)SSL_get_app_data(ssl);
  int64_t token = (int64_t)(intptr_t)arg;
  void (*dispatcher)(int64_t, int64_t) = SP_ATOMIC_LOAD(&sp_ssl_alpn_dispatcher, __ATOMIC_ACQUIRE);
  if (!c || !dispatcher) return SSL_TLSEXT_ERR_ALERT_FATAL;
  c->alpn_in = in;
  c->alpn_in_len = inlen;
  c->alpn_selected_len = 0;
  c->alpn_status = 1;
  sp_ssl_dispatch_arg call = { dispatcher, token, (int64_t)(c - sp_ssl_tab) };
  int exited = sp_exc_call_guarded(sp_ssl_dispatch_trampoline, &call, &c->alpn_exit);
  c->alpn_in = NULL;
  c->alpn_in_len = 0;
  if (exited || c->close_deferred) return SSL_TLSEXT_ERR_ALERT_FATAL;
  if (c->alpn_status == 0 && c->alpn_selected_len > 0 && c->alpn_selected_len <= 255) {
    *out = c->alpn_selected;
    *outlen = (unsigned char)c->alpn_selected_len;
    return SSL_TLSEXT_ERR_OK;
  }
  return SSL_TLSEXT_ERR_ALERT_FATAL;
}

const char *sp_ssl_alpn_protocol(sp_int h) {
  sp_ssl_conn *c = sp_ssl_at(h);
  const unsigned char *data = NULL;
  unsigned int len = 0;
  if (!c) { sp_ffi_bin_len = 0; return ""; }
  SSL_get0_alpn_selected(c->ssl, &data, &len);
  if (!data || len == 0 || len > (unsigned int)INT_MAX) {
    sp_ffi_bin_len = 0;
    return "";
  }
  sp_ffi_bin_len = (int)len;
  return (const char *)data;
}

static int sp_ssl_sni_cb(SSL *ssl, int *ad, void *arg) {
  (void)ad;
  const char *name = SSL_get_servername(ssl, TLSEXT_NAMETYPE_host_name);
  if (!name) return SSL_TLSEXT_ERR_OK;
  sp_ssl_conn *c = (sp_ssl_conn *)SSL_get_app_data(ssl);
  int64_t token = (int64_t)(intptr_t)arg;
  void (*dispatcher)(int64_t, int64_t) = SP_ATOMIC_LOAD(&sp_ssl_sni_dispatcher, __ATOMIC_ACQUIRE);
  if (!c || !dispatcher) return SSL_TLSEXT_ERR_ALERT_FATAL;
  c->sni_name = name;
  c->sni_status = 1;
  sp_ssl_dispatch_arg call = { dispatcher, token, (int64_t)(c - sp_ssl_tab) };
  int exited = sp_exc_call_guarded(sp_ssl_dispatch_trampoline, &call, &c->alpn_exit);
  c->sni_name = NULL;
  if (exited || c->close_deferred) return SSL_TLSEXT_ERR_ALERT_FATAL;
  return c->sni_status == 0 ? SSL_TLSEXT_ERR_OK : SSL_TLSEXT_ERR_ALERT_FATAL;
}

static SSL_CTX *sp_ssl_build_server_ctx(const char *chain, const char *curve, const char *priv,
                                        sp_int verify, sp_RbVal cert_store, sp_int min, sp_int max,
                                        sp_int alpn_token, sp_int sni_token, const char *tuning) {
  int dtls = sp_ssl_dtls(tuning);
  SSL_CTX *ctx = sp_ssl_server_ctx(chain, curve, priv, dtls);
  if (!ctx) return NULL;
  if (!sp_ssl_bounds(ctx, min, max, dtls)) { SSL_CTX_free(ctx); return NULL; }
  char *ca_file = NULL, *ca_path = NULL;
  if (!sp_ssl_tune(ctx, tuning, &ca_file, &ca_path)) { SSL_CTX_free(ctx); return NULL; }
  SSL_CTX_set_verify(ctx, (int)verify, sp_ssl_verify_cb);
  if (cert_store.tag != SP_TAG_NIL) {
    sp_X509_Store *store = (sp_X509_Store *)cert_store.v.p;
    if (store && store->store) SSL_CTX_set1_cert_store(ctx, store->store);
  }
  if (!sp_ssl_load_locations(ctx, ca_file, ca_path)) { SSL_CTX_free(ctx); return NULL; }
  if (alpn_token > 0) {
    SSL_CTX_set_alpn_select_cb(ctx, sp_ssl_alpn_select_cb, (void *)(intptr_t)alpn_token);
  }
  if (sni_token > 0) {
    SSL_CTX_set_tlsext_servername_callback(ctx, sp_ssl_sni_cb);
    SSL_CTX_set_tlsext_servername_arg(ctx, (void *)(intptr_t)sni_token);
  }
  return ctx;
}

sp_int sp_ssl_sni_switch(sp_int h, const char *chain, const char *curve, const char *priv,
                         sp_int verify, sp_RbVal cert_store, sp_int min, sp_int max, sp_int alpn_token,
                         const char *tuning) {
  sp_ssl_conn *c = sp_ssl_at(h);
  if (!c || c->close_deferred) return 0;
  sp_ssl_errbuf[0] = 0;
  SSL_CTX *ctx = sp_ssl_build_server_ctx(chain, curve, priv, verify, cert_store, min, max, alpn_token, 0, tuning);
  if (!ctx) return 0;
  if (!SSL_set_SSL_CTX(c->ssl, ctx)) {
    sp_ssl_note("SSL_set_SSL_CTX");
    SSL_CTX_free(ctx);
    return 0;
  }
  SSL_CTX_free(c->ctx);
  c->ctx = ctx;
  c->sni_status = 0;
  return 1;
}

sp_int sp_ssl_accept_nb(sp_int fd, const char *chain, const char *curve, const char *priv,
                        sp_int verify, sp_RbVal cert_store, sp_int min, sp_int max,
                        sp_int alpn_token, sp_int sni_token, sp_int mtu, const char *tuning) {
  SSL_CTX *ctx;
  SSL *ssl;
  int i;

  sp_ssl_want_state = 4;
  sp_ssl_errbuf[0] = 0;
  if (!(ctx = sp_ssl_build_server_ctx(chain, curve, priv, verify, cert_store, min, max, alpn_token, sni_token, tuning))) return -1;
  if (!(ssl = SSL_new(ctx))) { sp_ssl_note("SSL_new"); SSL_CTX_free(ctx); return -1; }
  SSL_set_accept_state(ssl);
  if (!sp_ssl_attach_io(ssl, fd)) {
    SSL_free(ssl); SSL_CTX_free(ctx);
    return -1;
  }
  if (mtu && !sp_ssl_apply_mtu(ssl, mtu)) {
    SSL_free(ssl); SSL_CTX_free(ctx);
    return -1;
  }
  /* Claimed last, as sp_ssl_setup claims it. */
  if ((i = sp_ssl_slot()) < 0) {
    sp_ssl_note("too many TLS connections");
    SSL_free(ssl); SSL_CTX_free(ctx);
    return -1;
  }
  sp_ssl_conn *c = &sp_ssl_tab[i];
  c->ssl = ssl;
  c->ctx = ctx;
  sp_ssl_set_transport(c, fd);
  c->alpn_in = NULL;
  c->alpn_in_len = 0;
  c->alpn_selected_len = 0;
  c->alpn_status = 1;
  c->sni_name = NULL;
  c->sni_status = 1;
  c->in_handshake = 0;
  c->close_deferred = 0;
  memset(&c->alpn_exit, 0, sizeof c->alpn_exit);
  SSL_set_app_data(ssl, c);
  sp_ssl_arm_nonblock(c);
  SP_ATOMIC_STORE(&c->in_use, 1, __ATOMIC_RELEASE);
  if (sp_ssl_handshake_step(c)) return -1;
  return i;
}

/* add_certificate's check, made when it is called, as CRuby makes it: the
   context an accept would build is built and dropped. 1 when the key is the
   certificate's, 0 with the reason in sp_ssl_last_error. */
sp_int sp_ssl_server_check(const char *chain, const char *curve, const char *priv) {
  SSL_CTX *ctx;

  sp_ssl_errbuf[0] = 0;
  if (!(ctx = sp_ssl_server_ctx(chain, curve, priv, 0))) return 0;
  SSL_CTX_free(ctx);
  return 1;
}
