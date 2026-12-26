/* sp_openssl.h -- what the two C files of the openssl package share.

   sp_openssl.c is the libcrypto half (digests, HMAC, KDFs, ciphers, keys,
   certificates and the X509 store) and sp_openssl_ssl.c the libssl half
   (contexts, the handshake and the record layer). Each is an object of its
   own, so a program that calls nothing of the TLS half links neither that
   object nor libssl. The TLS half reads the connection table and the helpers
   the libcrypto half keeps; nothing in the libcrypto half calls back into the
   TLS half. */
#ifndef SP_OPENSSL_H
#define SP_OPENSSL_H

#if defined(__linux__) && !defined(_GNU_SOURCE)
# define _GNU_SOURCE /* dirfd, struct stat st_mtim/st_ctim under strict -std=c11 */
#endif
#include "spinel/runtime.h"
#include "sp_sched.h"
#if defined(_WIN32) && !defined(_WINSOCKAPI_)
# include <sys/time.h>
# define _WINSOCKAPI_
#endif
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>
#include <openssl/pem.h>
#include <openssl/ec.h>
#include <openssl/bn.h>
#include <openssl/objects.h>
#include <openssl/evp.h>
#include <openssl/ecdsa.h>
#include <openssl/rsa.h>
#include <openssl/crypto.h>
#include <openssl/hmac.h>
#if !defined(LIBRESSL_VERSION_NUMBER) && OPENSSL_VERSION_NUMBER >= 0x30000000L
# include <openssl/decoder.h>
# include <openssl/core_names.h>
# include <openssl/params.h>
#endif
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#if !defined(_WIN32)
# include <dirent.h>
# include <errno.h>
# include <sys/stat.h>
# if defined(SP_THREADS)
#  include <pthread.h>
# endif
#endif

#if !defined(LIBRESSL_VERSION_NUMBER) && OPENSSL_VERSION_NUMBER >= 0x30000000L
# define SP_MD_FETCH(name) EVP_MD_fetch(NULL, name, NULL)
# define SP_MD_FREE(md) EVP_MD_free((EVP_MD *)(md))
#else
# define SP_MD_FETCH(name) EVP_get_digestbyname(name)
# define SP_MD_FREE(md) ((void)(md))
#endif
/* Version floor and the one API that moved. SSL_get1_peer_certificate is
   OpenSSL 3.0's name for what 1.1 called SSL_get_peer_certificate, and
   LibreSSL keeps the old one; the rest of what this file uses
   (TLS_client_method, SSL_set1_host, SSL_CTX_set_min_proto_version) arrived in
   OpenSSL 1.1.0 and LibreSSL 3.5. Below that the file will not compile, and a
   #error says so rather than leaving a page of diagnostics about missing
   declarations. */
#if defined(LIBRESSL_VERSION_NUMBER)
# if LIBRESSL_VERSION_NUMBER < 0x3010000fL
#  error "sp_openssl.c needs LibreSSL 3.1 or newer"
# endif
# define SP_SSL_PEER_CERT(ssl) SSL_get_peer_certificate(ssl)
#elif OPENSSL_VERSION_NUMBER < 0x10100000L
# error "sp_openssl.c needs OpenSSL 1.1.0 or newer"
#elif OPENSSL_VERSION_NUMBER < 0x30000000L
# define SP_SSL_PEER_CERT(ssl) SSL_get_peer_certificate(ssl)
#else
# define SP_SSL_PEER_CERT(ssl) SSL_get1_peer_certificate(ssl)
#endif

/* EVP_CTRL_AEAD_SET_IVLEN is the generic spelling of what older headers call
   EVP_CTRL_GCM_SET_IVLEN, and for GCM the two are the same control: OpenSSL
   defines the GCM name AS the AEAD one. A header set that has only the older
   name (LibreSSL 3.1.5) gets it here rather than failing to compile (#4253). */
#if !defined(EVP_CTRL_AEAD_SET_IVLEN) && defined(EVP_CTRL_GCM_SET_IVLEN)
# define EVP_CTRL_AEAD_SET_IVLEN EVP_CTRL_GCM_SET_IVLEN
#endif
#if !defined(EVP_CTRL_AEAD_GET_TAG) && defined(EVP_CTRL_GCM_GET_TAG)
# define EVP_CTRL_AEAD_GET_TAG EVP_CTRL_GCM_GET_TAG
#endif
#if !defined(EVP_CTRL_AEAD_SET_TAG) && defined(EVP_CTRL_GCM_SET_TAG)
# define EVP_CTRL_AEAD_SET_TAG EVP_CTRL_GCM_SET_TAG
#endif

#define SP_SSL_MAX 256          /* concurrent TLS connections per process */
#define SP_SSL_BUF 65536

typedef struct {
  SSL                 *ssl;
  SSL_CTX             *ctx;
  int                  fd;
  int                  in_use;        /* 0 free, 2 claimed and being filled, 1 live */
  int                  nonblock;      /* O_NONBLOCK armed by the first non-blocking read */
  const unsigned char *alpn_in;       /* client ALPN wire list, live only inside callback */
  unsigned int         alpn_in_len;
  unsigned char        alpn_selected[256];
  unsigned int         alpn_selected_len;
  int                  alpn_status;   /* 0 selected, 1 fatal alert */
  const char          *sni_name;      /* client SNI hostname, live only inside callback */
  int                  sni_status;    /* 0 ok/switched, 1 fatal alert */
  int                  in_handshake;  /* > 0 while SSL_do_handshake is active on this slot */
  int                  close_deferred;/* 1 when close/discard was called during in_handshake */
  sp_exc_guard_state   alpn_exit;     /* non-local exit captured across OpenSSL frames */
} sp_ssl_conn;
struct sp_X509_Store_s {
  sp_int cls_id;
  X509_STORE *store;
  /* what the last #verify left: whether there was one, its X509_V_ code, and
     its chain as x509_load lays certificates out */
  int verified, error;
  char *chain;
  size_t chain_len;
};
typedef struct sp_X509_Store_s sp_X509_Store;
typedef struct { char *p; size_t cap; } sp_x509_out;
typedef struct {
  X509_STORE_CTX *store;
  int             ok;
  int             result;
} sp_ssl_vcall;

/* defined in sp_openssl.c, used by sp_openssl_ssl.c too */
EVP_PKEY *sp_ec_evp_private(const char *curve, const char *priv);
EVP_PKEY *sp_rsa_evp_private(const char *der);
void sp_ssl_arm_nonblock(sp_ssl_conn *c);
sp_ssl_conn *sp_ssl_at(sp_int h);
X509_STORE *sp_ssl_default_store(void);
unsigned int sp_ssl_host_flags(X509 *leaf);
void sp_ssl_note(const char *what);
int sp_ssl_slot(void);
char *sp_ssl_unhex(const char *hex, size_t *outlen);
void sp_ssl_vacate(sp_ssl_conn *c);
int sp_ssl_verify_chain(X509_STORE_CTX *sctx, void *arg);
int sp_x509_append(sp_x509_out *o, size_t *at, X509 *x);
const char *sp_x509_fail(const char *what);
extern void (*sp_ssl_alpn_dispatcher)(int64_t, int64_t);
extern SP_TLS char sp_ssl_errbuf[512];
extern void (*sp_ssl_sni_dispatcher)(int64_t, int64_t);
extern sp_ssl_conn sp_ssl_tab[SP_SSL_MAX];
extern void (*sp_ssl_verify_dispatcher)(int64_t, int64_t);
extern SP_TLS int sp_ssl_want_state;

#endif
