# Spinel bundled `openssl`.
#
# The spelling is CRuby's, deliberately: the goal is that a program written
# against CRuby compiles here, so inventing a shorter name would be worth
# nothing. What is missing is missing the way a subset is missing things --
# most of X509 is not here, and a program that uses it fails at COMPILE time
# with an unresolved call rather than at run time somewhere deep. Digest,
# HMAC, KDF, PKey::EC, Cipher, X509::Certificate and X509::Name are here; a
# certificate is its DER, read from PEM or DER or built and signed, and its
# fields read back, without its extensions (openssl/x509.rb). PKey::EC and Cipher are subsets of
# CRuby's in a second sense, each spelled out in its own file: EC keeps
# its key material as bytes, with BN and EC::Point wrappers for group order
# and public-point export, and Cipher keeps
# CRuby's object while buffering rather than streaming, over aes-128-gcm and
# aes-256-gcm, and over AES-CTR (aes-128-ctr, aes-192-ctr, aes-256-ctr),
# which streams.
#
# Spinel implements neither TLS nor any of the arithmetic below it.
# sp_openssl.c is glue over the system libssl and libcrypto, and the trust
# anchors are the operating system's, or the ones a program adds to an
# X509::Store of its own; nothing is bundled.
#
# SSLSocket is not an IO, exactly as in CRuby: it is an ordinary object that
# answers #to_io, which is why IO.select had to learn that protocol. The
# handle is an Integer naming a connection in the C table -- no SSL pointer
# is handed to a garbage-collected world.

# CRuby's openssl extension requires digest, so a program that requires only
# "openssl" can name the top-level Digest.
require "digest"
require "openssl/buffering"
require "openssl/digest"
require "openssl/cipher"
require "openssl/kdf"
require "openssl/pkey"
require "openssl/asn1"
require "openssl/x509"
require "openssl/random"

module OpenSSL
  # CRuby 4.0's bundled openssl gem: net/smtp and net/http test `defined?(OpenSSL::VERSION)` before any TLS.
  VERSION = "4.0.2"

  def self.fixed_length_secure_compare(a, b)
    a = comparison_string(a)
    b = comparison_string(b)
    Native.fixed_length_secure_compare(a, b) == 0
  end

  def self.secure_compare(a, b)
    hashed_a = Digest.digest("SHA256", comparison_string(a))
    hashed_b = Digest.digest("SHA256", comparison_string(b))
    fixed_length_secure_compare(hashed_a, hashed_b) && a == b
  end

  def self.comparison_string(value)
    case value
    when String then return value
    when nil, true, false then raise TypeError, "no implicit conversion of #{value.inspect} into String"
    end
    if value.respond_to?(:to_str, true)
      converted = value.__send__(:to_str)
      return converted if String === converted
      raise TypeError, "can't convert #{value.class} to String (#{value.class}#to_str gives #{converted.class})"
    end
    raise TypeError, "no implicit conversion of #{value.class} into String"
  end
  private_class_method :comparison_string

  module Native
    native_lib "openssl"
    native_obj "packages/openssl/sp_openssl.o"
    native_func :digest_bytes, [:string, :string], :cbinstr, "sp_openssl_digest"
    native_func :verify_digest, [:string], :int, "sp_openssl_verify_digest"
    native_func :verify_digest_free, [:int], :void, "sp_openssl_verify_digest_free"
    native_func :hmac_bytes, [:string, :string, :string], :cbinstr, "sp_openssl_hmac"
    native_func :pbkdf2, [:string, :string, :int, :int, :string], :string, "sp_openssl_pbkdf2"
    native_func :scrypt, [:string, :string, :any, :any, :any, :int], :string, "sp_openssl_scrypt"
    native_func :int_arg, [:any], :any, "sp_openssl_int_arg"
    native_func :long_arg, [:any], :int, "sp_openssl_long_arg"
    native_func :uint64_arg, [:any], :any, "sp_openssl_uint64_arg"
    native_func :fixed_length_secure_compare, [:string, :string], :int, "sp_openssl_fixed_length_secure_compare"
    native_func :last_error,   [],                    :string, "sp_ssl_last_error"
    native_func :library_version, [],                 :string, "sp_openssl_library_version"
    native_func :x509_default, [:int],                :string, "sp_x509_default"
    native_func :header_version, [],                  :string, "sp_openssl_header_version"
    native_func :header_version_number, [],           :int,    "sp_openssl_header_version_number"
    native_func :want,         [],                    :int,    "sp_ssl_want"
    native_func :alpn_offered, [:int],                :cbinstr, "sp_ssl_alpn_offered"
    native_func :alpn_select,  [:int, :string],       :int,     "sp_ssl_alpn_select"
    native_func :sni_name,     [:int],                :cbinstr, "sp_ssl_sni_name"
    native_func :sni_keep,     [:int],                :int,     "sp_ssl_sni_keep"
    # The store context of a verify_callback call, read through the address of
    # the call record the dispatcher is given (see StoreContext): preverify_ok,
    # error, error string, depth, current certificate and chain as DER, and the
    # answer the callback gives.
    native_func :vstore_ok,           [:int],        :int,     "sp_ssl_vstore_ok"
    native_func :vstore_error,        [:int],        :int,     "sp_ssl_vstore_error"
    native_func :vstore_set_error,    [:int, :int],  :void,    "sp_ssl_vstore_set_error"
    native_func :vstore_error_string, [:int],        :string,  "sp_ssl_vstore_error_string"
    native_func :vstore_depth,        [:int],        :int,     "sp_ssl_vstore_depth"
    native_func :vstore_cert_der,     [:int],        :cbinstr, "sp_ssl_vstore_cert_der"
    native_func :vstore_chain_len,    [:int],        :int,     "sp_ssl_vstore_chain_len"
    native_func :vstore_chain_der,    [:int, :int],  :cbinstr, "sp_ssl_vstore_chain_der"
    native_func :vstore_set_result,   [:int, :int],  :void,    "sp_ssl_vstore_set_result"
    # the library's SSL_OP_ constants (sp_ssl_ctx_value); a context's
    # defaults are NativeTLS.ctx_default's
    native_func :ctx_value,    [:int],                            :int, "sp_ssl_ctx_value"

    # EC, over the same object. Bytes in, bytes out, and an empty answer
    # means the reason is in last_error -- see openssl/pkey.rb.
    native_func :ec_generate,     [:string],                   :cbinstr, "sp_ec_generate"
    native_func :ec_public_bytes, [:string, :string],          :cbinstr, "sp_ec_public_bytes"
    native_func :ec_dh,           [:string, :string, :string], :cbinstr, "sp_ec_dh"

    # PKey.read: an EC or RSA key out of PEM or DER, as the half it carries
    # and the key's bytes. See openssl/pkey.rb.
    native_func :pkey_read,       [:string],                   :cbinstr, "sp_pkey_read"

    # AES-GCM, one shot. The whole operation in one call, because the Ruby
    # Cipher over it holds the state -- see openssl/cipher.rb. Encrypt answers
    # ciphertext || tag. Decrypt answers 0x01 || plaintext, 0x00 for a tag
    # failure, or "" for other errors; empty plaintext remains a success.
    native_func :aes_gcm_encrypt, [:string, :string, :string, :string, :string],
                :string, "sp_aes_gcm_encrypt"
    native_func :aes_gcm_decrypt, [:string, :string, :string, :string, :string, :string],
                :string, "sp_aes_gcm_decrypt"
    # AES-CTR: name, key, the message's IV, the byte offset into the
    # message, and the data; answers the transformed data, "" on failure.
    native_func :aes_ctr, [:string, :string, :string, :int, :string],
                :string, "sp_aes_ctr"
    # AES-CBC: name, key, chaining IV, data, encrypt (1/0), padding (1/0);
    # answers 0x01 || output on success, "" on failure.
    native_func :aes_cbc, [:string, :string, :string, :string, :int, :int],
                :string, "sp_aes_cbc"

    # ECDSA's last argument selects raw r || s (0) or ASN.1 DER (1).
    native_func :ecdsa_sign,    [:string, :string, :string, :int],          :cbinstr, "sp_ecdsa_sign"
    native_func :ecdsa_verify,  [:string, :string, :string, :string, :int], :int,     "sp_ecdsa_verify"
    native_func :ec_check_point, [:string, :string],                  :int,     "sp_ec_check_point"
    native_func :ec_curve_name, [:string, :int], :string, "sp_ec_curve_name"
    native_func :ec_group_order, [:string], :any, "sp_ec_group_order"
    native_func :ec_group_degree, [:string], :int, "sp_ec_group_degree"
    native_func :bn_integer, [:string, :int], :any, "sp_openssl_bn_integer"
    native_func :bn_string, [:any, :int], :cbinstr, "sp_openssl_bn_string"
    native_func :bn_compare, [:any, :any], :int, "sp_openssl_bn_compare"
    native_func :bn_num_bits, [:any], :int, "sp_openssl_bn_num_bits"
    native_func :ec_point_mul,    [:string, :string, :string], :cbinstr, "sp_ec_point_mul"
    native_func :ec_point_octets, [:string, :string, :int], :cbinstr, "sp_ec_point_octets"
    native_func :ec_export, [:string, :string, :string, :int, :int, :int], :cbinstr, "sp_ec_export"
    native_func :ed25519_sign, [:string, :string], :cbinstr, "sp_ed25519_sign"
    native_func :ed25519_verify, [:string, :string, :string, :int], :int, "sp_ed25519_verify"
    native_func :ed25519_verify_public, [:string, :string, :string, :int], :int, "sp_ed25519_verify_public"
    native_func :ed25519_public, [:string], :cbinstr, "sp_ed25519_public"

    # RSA verify over a public key given as its modulus and exponent bytes:
    # n, e, digest, data, signature, then PSS (1) or PKCS#1 v1.5 (0), and for
    # PSS the MGF1 digest and the salt length. See openssl/pkey.rb.
    native_func :rsa_verify, [:string, :string, :string, :string, :string, :int, :string, :int],
                :int, "sp_rsa_verify"
    # And signing, with a private key as its PKCS#1 DER: the DER, digest,
    # data, then PSS (1) or PKCS#1 v1.5 (0), the MGF1 digest and the salt
    # length. "" with the reason in last_error.
    native_func :rsa_sign, [:string, :string, :string, :int, :string, :int],
                :cbinstr, "sp_rsa_sign"
    # A public key's to_der: n and e in, the SubjectPublicKeyInfo DER out.
    native_func :rsa_public_der, [:string, :string], :cbinstr, "sp_rsa_public_der"
    # A new private key: bits and the public exponent as decimal digits in, its
    # PKCS#1 DER out; "" with the reason in last_error.
    native_func :rsa_generate, [:int, :string], :cbinstr, "sp_rsa_generate"

    # X509::Certificate: PEM or DER in, DER out, and "" with the reason in
    # last_error. x509_load answers each certificate as a 4-byte big-endian
    # length and its DER. See openssl/x509.rb.
    native_func :x509_der,  [:string], :cbinstr, "sp_x509_der"
    native_func :x509_load, [:string], :cbinstr, "sp_x509_load"
    native_func :x509_pem,  [:string], :cbinstr, "sp_x509_pem"
    # Building one: the DER (or "" for a new certificate), field records,
    # and a key as SSLContext hands it to the C (curve and scalar, or "" and
    # the RSA PKCS#1 DER; both "" to leave it unsigned) with a digest name.
    native_func :x509_build,  [:string, :string, :string, :string, :string], :cbinstr, "sp_x509_build"
    native_func :x509_field,  [:string, :int], :cbinstr, "sp_x509_field"
    native_func :x509_verify, [:string, :string], :int, "sp_x509_verify"
    # Certificate#extensions: a count, then each extension as a 4-byte length
    # and its DER; and one reading of an extension's DER behind a 0x01 byte.
    native_func :x509_extensions, [:string], :cbinstr, "sp_x509_extensions"
    native_func :x509_ext_field,  [:string, :int], :cbinstr, "sp_x509_ext_field"
    # X509::Name, which is its DER.
    native_func :x509_name_der,     [:string], :cbinstr, "sp_x509_name_der"
    native_func :x509_name_add,     [:string, :string, :string, :int], :cbinstr, "sp_x509_name_add"
    native_func :x509_name_oneline, [:string], :cbinstr, "sp_x509_name_oneline"
    native_func :x509_name_entries, [:string], :cbinstr, "sp_x509_name_entries"
    native_func :x509_name_cmp,     [:string, :string], :int, "sp_x509_name_cmp"
    native_func :x509_name_hash,    [:string, :int], :int, "sp_x509_name_hash"
    # X509::Store#add_cert: the store, and the certificate's DER.
    native_func :x509_store_add, [:any, :string], :int, "sp_x509_store_add"
    # X509::Store#verify: the store, the certificate's DER and the chain's as
    # x509_load lays them out; and what the last one left on the store.
    native_func :x509_store_verify, [:any, :string, :string], :int, "sp_x509_store_verify"
    native_func :x509_store_error,  [:any], :int, "sp_x509_store_error"
    native_func :x509_store_error_string, [:any], :string, "sp_x509_store_error_string"
    native_func :x509_store_chain,  [:any], :cbinstr, "sp_x509_store_chain"
    # ExtensionFactory: the subject's DER and fields, the issuer's, which of
    # them there are, and the extension's name and value.
    native_func :x509_ext_new, [:string, :string, :string, :string, :int, :string, :string], :cbinstr, "sp_x509_ext_new"

    ffi_lib "crypto"

    # X509::Store - for system CA cert loading, or a CA of the program's own.
    # Declared under its whole path, which is the name it answers to and the
    # one the reopening at the end of this file spells.
    native_struct "OpenSSL::X509::Store", "sp_X509_Store", "sp_X509_Store_free"
    native_new [], "sp_X509_Store_new"
    native_method :set_default_paths, [], :int, "sp_X509_Store_set_default_paths"
  end
  # The libssl half: TLS contexts, the handshake and the record layer, in
  # an object of its own (sp_openssl_ssl.c). Its object and libssl are linked
  # only when the program calls one of these, so a program that hashes or
  # encrypts and opens no TLS connection links libcrypto alone.
  module NativeTLS
    native_lib "openssl"
    native_obj "packages/openssl/sp_openssl_ssl.o"
    ffi_lib "ssl"
    native_func :pending,      [:int],                :int,    "sp_ssl_pending"
    native_func :close,        [:int],                :int,    "sp_ssl_close"
    native_func :discard,      [:int],                :int,    "sp_ssl_discard"
    native_func :peer_subject, [:int],                :string, "sp_ssl_peer_subject"
    # The peer's leaf as its DER, "" for none; and the RFC 5705 exporter,
    # 0x01 || the bytes, or "" with the reason in last_error.
    native_func :peer_cert,    [:int],                :cbinstr, "sp_ssl_peer_cert"
    native_func :check_host,   [:int, :string],       :int,    "sp_ssl_check_host"
    native_func :export_keying_material, [:int, :string, :int, :string, :int], :string,
                "sp_ssl_export_keying_material"
    native_func :version,      [:int],                :string, "sp_ssl_version"
    native_func :cipher,       [:int],                :string, "sp_ssl_cipher"
    # A context selects the protocol family for both bound checks and connections.
    native_func :dtls_version, [], :int, "sp_ssl_dtls_version"
    native_func :srtp_supported, [], :int, "sp_ssl_srtp_supported"
    native_func :srtp_check, [:string], :int, "sp_ssl_srtp_check"
    native_func :srtp_profile, [:int], :string, "sp_ssl_srtp_profile"
    native_func :set_mtu, [:int, :int], :int, "sp_ssl_set_mtu"
    native_func :io_size, [:int], :int, "sp_ssl_io_size"
    native_func :io_bytes, [:int], :cbinstr, "sp_ssl_io_bytes"
    native_func :io_result, [:int, :int, :string], :void, "sp_ssl_io_result"
    native_func :event_timeout, [:int], :float, "sp_ssl_event_timeout"
    native_func :handle_events, [:int], :int, "sp_ssl_handle_events"
    native_func :connect_nb,   [:int, :string, :string, :int, :int, :any, :string, :string, :string, :int, :int, :string, :int, :string], :int,
                "sp_ssl_connect_nb"
    native_func :handshake_cont, [:int],              :int,    "sp_ssl_handshake_cont"
    native_func :read_nb,      [:int, :int],          :string, "sp_ssl_read_nb"
    native_func :write_nb,     [:int, :string, :int], :int,    "sp_ssl_write_nb"
    # A context's own certificates as x509_load lays them out, the leaf
    # first, and its key as its curve and scalar: a server's, and a client's
    # for a server that asks. See SSLContext below.
    native_func :accept_nb,    [:int, :string, :string, :string, :int, :any, :int, :int, :int, :int, :int, :string], :int, "sp_ssl_accept_nb"
    native_func :alpn_protocol, [:int],               :cbinstr, "sp_ssl_alpn_protocol"
    native_func :sni_switch,   [:int, :string, :string, :string, :int, :any, :int, :int, :int, :string], :int, "sp_ssl_sni_switch"
    native_func :server_check, [:string, :string, :string],       :int, "sp_ssl_server_check"
    native_func :proto_check,  [:int, :int, :int],                :int, "sp_ssl_proto_check"
    # The last argument of connect_nb and accept_nb is the context's
    # settings as SSLContext#tuning writes them. cipher_list answers the
    # ciphers a list enables, "" for a list that matches none.
    native_func :cipher_list,  [:string],                         :string, "sp_ssl_cipher_list"
    # a context's defaults: 0 its options, 1 its session cache mode
    native_func :ctx_default,  [:int],                            :int, "sp_ssl_ctx_default"
  end
  module AlpnCallback
    ffi_source <<~C
      #include <stdint.h>
      void sp_ssl_set_alpn_dispatcher(void (*)(int64_t, int64_t));
      void sp_ssl_set_sni_dispatcher(void (*)(int64_t, int64_t));
      void sp_ssl_set_verify_dispatcher(void (*)(int64_t, int64_t));
      void sp_ssl_set_io_dispatcher(void (*)(int64_t, int64_t));
    C
    # The type of the ALPN, SNI, verification and IO dispatchers. C calls them
    # back only inside this package's own libssl calls, none of them
    # offloaded: a program's own `offload: true` stays allowed.
    ffi_callback :alpn_dispatch_fn, [:int64, :int64], :void, package_only: true
    ffi_func :sp_ssl_set_alpn_dispatcher, [:alpn_dispatch_fn], :void
    ffi_func :sp_ssl_set_sni_dispatcher, [:alpn_dispatch_fn], :void
    ffi_func :sp_ssl_set_verify_dispatcher, [:alpn_dispatch_fn], :void
    ffi_func :sp_ssl_set_io_dispatcher, [:alpn_dispatch_fn], :void
  end

  # CRuby's: the version of the headers the package was compiled with.
  OPENSSL_VERSION = Native.header_version.b.freeze
  OPENSSL_VERSION_NUMBER = Native.header_version_number

  # CRuby's: the version text of the library the program runs with.
  OPENSSL_LIBRARY_VERSION = Native.library_version.b.freeze

  module X509
    DEFAULT_CERT_AREA = Native.x509_default(0).b.freeze
    DEFAULT_CERT_DIR = Native.x509_default(1).b.freeze
    DEFAULT_CERT_FILE = Native.x509_default(2).b.freeze
    DEFAULT_CERT_DIR_ENV = Native.x509_default(3).b.freeze
    DEFAULT_CERT_FILE_ENV = Native.x509_default(4).b.freeze
    DEFAULT_PRIVATE_DIR = Native.x509_default(5).b.freeze
  end

  module SSL
    VERIFY_NONE = 0
    VERIFY_PEER = 1
    OP_ALL = Native.ctx_value(2)
    OP_NO_COMPRESSION = Native.ctx_value(3)
    OP_NO_TICKET = Native.ctx_value(4)
    OP_NO_SSLv2 = Native.ctx_value(5)
    OP_NO_SSLv3 = Native.ctx_value(6)
    OP_NO_TLSv1 = Native.ctx_value(7)
    OP_NO_TLSv1_1 = Native.ctx_value(8)
    OP_NO_TLSv1_2 = Native.ctx_value(9)
    OP_NO_TLSv1_3 = Native.ctx_value(10)
    OP_CIPHER_SERVER_PREFERENCE = Native.ctx_value(11)
    OP_NO_RENEGOTIATION = Native.ctx_value(12)
    OP_NO_QUERY_MTU = Native.ctx_value(13)
    OP_COOKIE_EXCHANGE = Native.ctx_value(14)
    OP_CISCO_ANYCONNECT = Native.ctx_value(15)
    VERIFY_FAIL_IF_NO_PEER_CERT = 2
    VERIFY_CLIENT_ONCE = 4

    # The protocol versions SSLContext#min_version= and #max_version= take,
    # numbered as OpenSSL numbers them, as CRuby's are.
    SSL2_VERSION = 0x0002
    SSL3_VERSION = 0x0300
    TLS1_VERSION = 0x0301
    TLS1_1_VERSION = 0x0302
    TLS1_2_VERSION = 0x0303
    TLS1_3_VERSION = 0x0304
    DTLS1_VERSION = 0xfeff
    DTLS1_2_VERSION = 0xfefd
    DTLS1_3_VERSION = 0xfefc

    class SSLError < OpenSSLError
    end

    # CRuby raises these, not an SSLError extended with a module at run time.
    # A non-blocking TLS read can need the socket to become WRITABLE before it
    # can read -- a renegotiating peer does that -- so the two directions are
    # separate classes and the caller waits on the right one:
    #
    #   begin
    #     data = ssl.read_nonblock(4096)
    #   rescue IO::WaitReadable
    #     IO.select([ssl]); retry
    #   rescue IO::WaitWritable
    #     IO.select(nil, [ssl]); retry
    #   end
    class SSLErrorWaitReadable < SSLError
      include IO::WaitReadable
    end

    class SSLErrorWaitWritable < SSLError
      include IO::WaitWritable
    end

    # The members an outbound HTTPS client reaches, and the certificate and
    # key a server presents. set_params is the one Net::HTTP calls; the rest
    # of CRuby's forty-odd accessors are not here.
    #
    # A context holds its certificates and key as the objects it was given,
    # and each accept or connect builds OpenSSL's context from their bytes
    # (#9341): there is no setup step, and nothing to free. A client sends
    # them to a server that asks for a certificate.
    #
    # verify_mode reads VERIFY_PEER until it is set, and a client verifies
    # then, where CRuby's reads VERIFY_NONE and accepts any certificate: a
    # deliberate difference (docs/limitations.md). A server asks for a client
    # certificate only once the program has set it, as CRuby's does.
    class SSLContext
      attr_reader :verify_mode
      attr_accessor :verify_hostname
      attr_accessor :cert_store
      attr_accessor :cert
      attr_accessor :key
      attr_accessor :extra_chain_cert
      attr_accessor :alpn_protocols
      attr_reader :alpn_select_cb
      attr_reader :servername_cb
      attr_accessor :ca_file
      attr_accessor :ca_path
      attr_accessor :timeout
      attr_accessor :session_id_context
      attr_reader :verify_callback
      attr_accessor :verify_depth

      SESSION_CACHE_OFF = 0
      SESSION_CACHE_CLIENT = 1
      SESSION_CACHE_SERVER = 2
      SESSION_CACHE_BOTH = 3
      SESSION_CACHE_NO_AUTO_CLEAR = 0x80
      SESSION_CACHE_NO_INTERNAL = 0x300
      SESSION_CACHE_NO_INTERNAL_LOOKUP = 0x100
      SESSION_CACHE_NO_INTERNAL_STORE = 0x200

      def self.dtls
        raise SSLError, "DTLS requires OpenSSL 3.2 or later with DTLS enabled" if NativeTLS.dtls_version == 0
        ctx = self.new
        ctx.send(:__use_dtls)
        ctx
      end

      private def __use_dtls
        @dtls = true
      end

      def proto_dtls = @dtls

      def initialize(version = nil)
        @dtls = false
        @srtp_profiles = nil
        @verify_mode = VERIFY_PEER
        @setup_verify_mode = nil
        @verify_hostname = true
        @cert_store = nil
        @cert = nil
        @key = nil
        @extra_chain_cert = nil
        @alpn_protocols = nil
        @alpn_select_cb = nil
        @servername_cb = nil
        @added_chain = ""
        @added_key = nil
        @verify_mode_set = false
        @min_proto = 0
        @max_proto = 0
        @ciphers = nil
        @options = nil
        @session_cache_mode = nil
        @ca_file = nil
        @ca_path = nil
        @timeout = nil
        @session_id_context = nil
        @verify_callback = nil
        @verify_depth = nil
        self.ssl_version = version unless version.nil?
      end

      # The writer validates the list immediately. Each new connection
      # uses the same bytes even if the caller later changes the string.
      def srtp_profiles=(value)
        check_frozen
        profiles = SSLContext.string_arg(value)
        snapshot = profiles.dup
        raise SSLError, Native.last_error if NativeTLS.srtp_check(snapshot) == 0
        @srtp_profiles = snapshot
        profiles
      end

      # CRuby's: the cipher list for TLS 1.2 and below, a String in OpenSSL's
      # list syntax or an Array of names (or of [name, version, bits,
      # alg_bits] entries, as ciphers answers them), joined with ":". A list
      # that matches no cipher raises as CRuby's does, when it is set. The
      # TLS 1.3 suites are not part of it.
      def ciphers=(list)
        check_frozen
        return list if list.nil?
        spec = SSLContext.cipher_spec(list)
        if spec.empty?
          raise SSLError, "SSL_CTX_set_cipher_list: no cipher match"
        end
        if NativeTLS.cipher_list(spec).empty?
          reason = Native.last_error.split(":").last.to_s.strip
          reason = "no cipher match" if reason.empty? || reason.start_with?("SSL_CTX")
          raise SSLError, "SSL_CTX_set_cipher_list: #{reason}"
        end
        @ciphers = spec
        list
      end

      # CRuby's: [name, protocol version, bits, alg_bits] for each cipher the
      # context enables, the default list until ciphers= is called.
      def ciphers
        out = []
        NativeTLS.cipher_list(@ciphers || "").each_line do |line|
          f = line.chomp.split("\t")
          out << [f[0], f[1], f[2].to_i, f[3].to_i]
        end
        out
      end

      def self.cipher_spec(list)
        return SSLContext.string_arg(list) unless list.is_a?(Array)
        names = []
        list.each do |entry|
          if entry.is_a?(Array)
            names << SSLContext.string_arg(entry[0])
          else
            names << SSLContext.string_arg(entry)
          end
        end
        names.join(":")
      end

      # CRuby's: the SSL_OP_* flags, read from a new context until set. nil
      # sets OP_ALL.
      def options
        @options.nil? ? NativeTLS.ctx_default(0) : @options
      end

      def options=(value)
        check_frozen
        if value.nil?
          @options = SSL::OP_ALL
        else
          n = SSLContext.integer_arg(value)
          if n >= 18446744073709551616 || n < -9223372036854775808
            raise RangeError, "bignum too big to convert into 'unsigned long'"
          end
          @options = n < 0 ? n + 18446744073709551616 : n
        end
        value
      end

      # CRuby's NUM2LONG: an Integer as is, a Float truncated, anything else
      # a TypeError.
      # CRuby converts a value handed to a C int with NUM2INT, which raises
      # RangeError for one outside the int range (at SSLSocket.new).
      def self.c_int_arg(value)
        return value if value >= -2147483648 && value <= 2147483647
        raise RangeError, "integer #{value} #{value > 0 ? "too big" : "too small"} to convert to 'int'"
      end

      def self.integer_arg(value)
        return value if value.is_a?(Integer)
        return value.to_i if value.is_a?(Float)
        what = value.nil? ? "from nil to integer" : "of #{value.inspect} into Integer"
        what = "of #{value.class} into Integer" unless value.nil? || value == true || value == false
        raise TypeError, "no implicit conversion #{what}"
      end

      def self.string_arg(value)
        s = OpenSSL.send(:comparison_string, value)
        raise ArgumentError, "string contains null byte" if s.include?("\0")
        s
      end

      def session_cache_mode
        @session_cache_mode.nil? ? NativeTLS.ctx_default(1) : @session_cache_mode
      end

      def session_cache_mode=(mode)
        n = SSLContext.integer_arg(mode)
        if n >= 9223372036854775808 || n < -9223372036854775808
          raise RangeError, "bignum too big to convert into 'long'"
        end
        @session_cache_mode = n & 4294967295
        mode
      end

      # CRuby's, which is deprecated: a method name such as :TLSv1_2, :SSLv23
      # or :TLSv1_2_server sets both protocol bounds to that version (SSLv23
      # and TLS give none). A name that is not one raises ArgumentError, and
      # one that is not a Symbol or String raises TypeError. The reader does
      # not exist.
      SSL_METHODS = ["SSLv23", "SSLv2", "SSLv3", "TLSv1", "TLSv1_1", "TLSv1_2"]
      SSL_METHOD_VERSIONS = [0, SSL2_VERSION, SSL3_VERSION, TLS1_VERSION, TLS1_1_VERSION, TLS1_2_VERSION]

      def ssl_version=(method)
        name = method.is_a?(Symbol) ? method.to_s : OpenSSL.send(:comparison_string, method)
        name = name[0, name.size - 7] if name.end_with?("_client")
        name = name[0, name.size - 7] if name.end_with?("_server")
        i = SSL_METHODS.index(name)
        raise ArgumentError, "unknown SSL method `#{name}'" if i.nil?
        v = SSL_METHOD_VERSIONS[i]
        SSLContext.check_proto(v, v, @dtls)
        @min_proto = v
        @max_proto = v
        method
      end

      # Not CRuby's: the settings SSLSocket#connect and #accept hand to the
      # C as one text, a line "<letter>:<value>" for each one set.
      def tuning
        t = @dtls ? "D:1\n" : ""
        t += "s:#{@srtp_profiles.unpack1("H*")}\n" if @srtp_profiles
        t += "c:#{@ciphers.unpack1("H*")}\n" if @ciphers
        t += "o:#{@options}\n" unless @options.nil?
        t += "m:#{@session_cache_mode}\n" unless @session_cache_mode.nil?
        t += "t:#{SSLContext.integer_arg(@timeout)}\n" unless @timeout.nil?
        t += "d:#{SSLContext.c_int_arg(SSLContext.integer_arg(@verify_depth))}\n" unless @verify_depth.nil?
        t += "f:#{SSLContext.string_arg(@ca_file).unpack1("H*")}\n" unless @ca_file.nil?
        t += "p:#{SSLContext.string_arg(@ca_path).unpack1("H*")}\n" unless @ca_path.nil?
        t += "i:#{session_id_bytes.unpack1("H*")}\n" unless @session_id_context.nil?
        t
      end

      # Not CRuby's: the session id context as the C takes it, at most 32
      # bytes, as SSL_CTX_set_session_id_context checks.
      def session_id_bytes
        id = OpenSSL.send(:comparison_string, @session_id_context)
        if id.bytesize > 32
          raise SSLError, "SSL_CTX_set_session_id_context: ssl session id context too long"
        end
        id
      end
      private :session_id_bytes

      # CRuby's: SSLSocket.new calls it. The context is frozen from the first
      # call on, which returns true; a later call returns nil.
      def setup
        return nil if frozen?
        freeze
        session_id_bytes unless @session_id_context.nil?
        true
      end

      # CRuby's freeze sets the context up too: the mode is read here, once (to_int is asked once, as CRuby asks
      # it), and a value that is no mode raises before the context freezes.
      def freeze
        return self if frozen?
        @setup_verify_mode = checked_verify_mode
        super
      end

      # CRuby's context cannot be copied, by dup or clone
      def initialize_copy(other)
        raise NoMethodError, "undefined method 'initialize_copy' for an instance of #{self.class}"
      end
      private :initialize_copy

      def alpn_select_cb=(cb)
        check_frozen
        AlpnCallback.sp_ssl_set_alpn_dispatcher(SSL.method(:alpn_dispatch)) if cb
        @alpn_select_cb = cb
      end

      def servername_cb=(cb)
        check_frozen
        AlpnCallback.sp_ssl_set_sni_dispatcher(SSL.method(:sni_dispatch)) if cb
        @servername_cb = cb
      end

      def verify_callback=(cb)
        check_frozen
        AlpnCallback.sp_ssl_set_verify_dispatcher(SSL.method(:verify_dispatch)) if cb
        @verify_callback = cb
      end

      def verify_mode=(mode)
        @verify_mode = mode
        @setup_verify_mode = nil
        @verify_mode_set = true
        mode
      end

      # CRuby's defaults, VERIFY_PEER and verify_hostname, with what params
      # gives for those two, set through the writer as CRuby's set_params
      # sets them: Net::SMTP's tls_verify: false passes VERIFY_NONE here, and
      # a server context asks for a client certificate unless params says
      # VERIFY_NONE. min_version, max_version, cert_store, cert, key,
      # extra_chain_cert and alpn_protocols go to their writers too, in the
      # order params gives them, as CRuby sends each key to its writer: an
      # unknown version raises here, and a bound set before it stays (so
      # Net::SMTP's ssl_context_params: { cert_store: store } trusts that
      # store). The other keys CRuby's takes name members this context does
      # not have, and are not read. The answer is CRuby's: the defaults merged with
      # params, without :options.
      def set_params(params = nil)
        check_frozen
        mode = VERIFY_PEER
        hostname = true
        merged = {}
        merged[:verify_mode] = VERIFY_PEER
        merged[:verify_hostname] = true
        unless params.nil?
          mode = params[:verify_mode] if params.key?(:verify_mode)
          hostname = params[:verify_hostname] ? true : false if params.key?(:verify_hostname)
          params.each { |name, value| merged[name] = value unless name == :options }
        end
        self.verify_mode = mode
        @verify_hostname = hostname
        unless params.nil?
          params.each_key do |name|
            if name == :min_version
              self.min_version = params[:min_version]
            elsif name == :max_version
              self.max_version = params[:max_version]
            elsif name == :cert_store
              self.cert_store = params[:cert_store]
            elsif name == :cert
              self.cert = params[:cert]
            elsif name == :key
              self.key = params[:key]
            elsif name == :extra_chain_cert
              self.extra_chain_cert = params[:extra_chain_cert]
            elsif name == :alpn_protocols
              self.alpn_protocols = params[:alpn_protocols]
            elsif name == :servername_cb
              self.servername_cb = params[:servername_cb]
            elsif name == :verify_depth
              self.verify_depth = params[:verify_depth]
            elsif name == :verify_callback
              self.verify_callback = params[:verify_callback]
            end
          end
        end
        merged
      end

      # CRuby's: the oldest and newest protocol version a connection made
      # with this context may use, as an Integer constant (TLS1_2_VERSION), a
      # Symbol or String naming one (:TLS1_2), or nil for no bound. Checked
      # when it is called, as CRuby checks it, and a bound OpenSSL refuses
      # leaves the one before it. Without a minimum the TLS floor is 1.2, as
      # for a context that never set one; a program can set a lower one.
      def min_version=(version)
        check_frozen
        v = SSLContext.proto_version(version)
        SSLContext.check_proto(v, @max_proto, @dtls)
        @min_proto = v
        version
      end

      def max_version=(version)
        check_frozen
        v = SSLContext.proto_version(version)
        SSLContext.check_proto(@min_proto, v, @dtls)
        @max_proto = v
        version
      end

      # Not CRuby's: the bounds SSLSocket#connect and #accept hand to the C,
      # 0 where none was set.
      def proto_min = @min_proto
      def proto_max = @max_proto

      # The names CRuby takes, matched as CRuby matches them: by the name's
      # first letters, so :TLS is TLS1 and "" is SSL2, which OpenSSL then
      # refuses.
      PROTO_NAMES = ["SSL2", "SSL3", "TLS1", "TLS1_1", "TLS1_2", "TLS1_3"]
      PROTO_NUMBERS = [SSL2_VERSION, SSL3_VERSION, TLS1_VERSION, TLS1_1_VERSION, TLS1_2_VERSION, TLS1_3_VERSION]

      def self.proto_version(version)
        return 0 if version.nil?
        if version.is_a?(Integer)
          raise RangeError, "integer #{version} too big to convert to 'int'" if version > 2_147_483_647
          raise RangeError, "integer #{version} too small to convert to 'int'" if version < -2_147_483_648
          return version
        end
        name = version.is_a?(Symbol) ? version.to_s : OpenSSL.send(:comparison_string, version)
        i = 0
        while i < PROTO_NAMES.size
          return PROTO_NUMBERS[i] if PROTO_NAMES[i].start_with?(name)
          i += 1
        end
        # DTLS first appeared in ruby/openssl 4.1, which requires a full name.
        return DTLS1_VERSION if name == "DTLS1"
        return DTLS1_2_VERSION if name == "DTLS1_2"
        return DTLS1_3_VERSION if name == "DTLS1_3" && NativeTLS.dtls_version == DTLS1_3_VERSION
        raise ArgumentError, "unrecognized version #{name.inspect}"
      end

      def self.check_proto(min, max, dtls)
        case NativeTLS.proto_check(min, max, dtls ? 1 : 0)
        when 1 then raise SSLError, "SSL_CTX_set_min_proto_version"
        when 2 then raise SSLError, "SSL_CTX_set_max_proto_version"
        end
        nil
      end

      # A frozen context raises before a writer reads its argument, as CRuby's.
      def check_frozen
        raise FrozenError, "can't modify frozen #{self.class}: #{inspect}" if frozen?
      end

      # Not CRuby's: the verify_mode SSLSocket#accept hands to the C, which is
      # VERIFY_NONE until the program sets one.
      def accept_verify_mode
        @verify_mode_set ? checked_verify_mode : VERIFY_NONE
      end

      # Not CRuby's name: verify_mode as the handshake takes it. CRuby keeps what was given and raises when the
      # context is set up: nil asks for no verification, a value that is no number is a TypeError, and one outside
      # a C int a RangeError.
      def checked_verify_mode
        # (only a set-up context, which is frozen, keeps it: a copy that takes a new mode reads that one)
        return @setup_verify_mode if frozen? && !@setup_verify_mode.nil?
        mode = @verify_mode
        return VERIFY_NONE if mode.nil?
        unless mode.respond_to?(:to_int)
          name = mode == true || mode == false ? mode.to_s : mode.class
          raise TypeError, "no implicit conversion of #{name} into Integer"
        end
        # (NUM2LONG's Float range, which NaN is outside too)
        if mode.is_a?(Float) && !(mode >= -9223372036854775808.0 && mode < 9223372036854775807.0)
          text = mode.nan? ? "NaN" : mode.infinite? ? (mode > 0 ? "Inf" : "-Inf") : format("%.10g", mode)
          raise RangeError, "float #{text} out of range of integer"
        end
        value = mode.to_int
        raise TypeError, "can't convert #{mode.class} to Integer (#{mode.class}#to_int gives #{value.class})" unless value.is_a?(Integer)
        raise RangeError, "bignum too big to convert into 'long'" unless value.bit_length < 64
        SSLContext.c_int_arg(value)
      end

      # CRuby's, and checked when it is called, as CRuby checks it: a key
      # without its private half, or one that is not the certificate's, raises
      # here rather than at the first accept. It leaves cert, key and
      # extra_chain_cert as they were, as in CRuby. The key is a PKey::EC or
      # a PKey::RSA. A second call replaces the first, where CRuby keeps one
      # certificate per kind of key, an EC one and an RSA one side by side.
      def add_certificate(certificate, pkey, extra_certs = nil)
        check_frozen
        raise ArgumentError, "private key is needed" unless pkey.private?
        chain = SSLContext.chain_bytes(certificate, extra_certs)
        if NativeTLS.server_check(chain, SSLContext.key_curve(pkey), SSLContext.key_bytes(pkey)) != 1
          raise ArgumentError, "public key mismatch"
        end
        @added_chain = chain
        @added_key = pkey
        self
      end

      # Not CRuby's: what SSLSocket#accept and #connect hand to the C. cert=
      # and key= win over add_certificate when both are set, as in CRuby,
      # whose setup applies them after it; extra_chain_cert is sent with
      # either. With neither, all three are empty: a server's handshake fails
      # as CRuby's does without a certificate, and a client sends none.
      def own_chain
        if @cert && @key
          SSLContext.chain_bytes(@cert, @extra_chain_cert)
        elsif @added_key
          @added_chain + SSLContext.chain_bytes(nil, @extra_chain_cert)
        else
          ""
        end
      end

      def own_key
        @cert && @key ? @key : @added_key
      end

      # Not CRuby's: a private key as the C takes it, an EC key as its curve
      # and scalar, an RSA key as an empty curve and its PKCS#1 DER.
      def self.key_curve(key)
        key.is_a?(PKey::EC) ? key.curve : ""
      end

      def self.key_bytes(key)
        key.is_a?(PKey::EC) ? key.private_key_bytes : key.to_der
      end

      # Each certificate as a 4-byte big-endian length and its DER, the leaf
      # first: the layout Native.x509_load answers in.
      def self.chain_bytes(leaf, extra)
        out = "".b
        out << [leaf.to_der.bytesize].pack("N") << leaf.to_der if leaf
        (extra || []).each { |c| out << [c.to_der.bytesize].pack("N") << c.to_der }
        out
      end

      def alpn_protos_bytes
        protos = @alpn_protocols
        return "" if protos.nil?
        SSLContext.encode_alpn(protos)
      end

      def self.encode_alpn(protos)
        out = "".b
        protos.each do |p|
          s = OpenSSL.send(:comparison_string, p)
          if s.empty? || s.bytesize > 255
            raise SSLError, "Advertised protocol must have length 1..255"
          end
          out << [s.bytesize].pack("C") << s.b
        end
        out
      end

      def self.decode_alpn(wire)
        out = []
        i = 0
        n = wire.bytesize
        while i < n
          len = wire.getbyte(i)
          i += 1
          break if len.nil? || i + len > n
          out << wire.byteslice(i, len)
          i += len
        end
        out
      end
    end

    ALPN_LOCK = Thread::Mutex.new
    ALPN_SOCKETS = {}

    def self.alpn_register(sock)
      ALPN_LOCK.synchronize do
        @alpn_next_token = (@alpn_next_token || 0) + 1
        token = @alpn_next_token
        ALPN_SOCKETS[token] = sock
        token
      end
    end

    def self.alpn_unregister(token)
      return if token == 0
      ALPN_LOCK.synchronize { ALPN_SOCKETS.delete(token) }
      nil
    end

    def self.alpn_dispatch(token, slot)
      sock = nil
      begin
        sock = ALPN_LOCK.synchronize { ALPN_SOCKETS[token] }
        return nil unless sock
        wire = Native.alpn_offered(slot)
        sock.__alpn_select(slot, wire)
      rescue Exception => e
        sock.__alpn_record_error(e) if sock
      end
      nil
    end

    def self.sni_dispatch(token, slot)
      sock = nil
      begin
        sock = ALPN_LOCK.synchronize { ALPN_SOCKETS[token] }
        return nil unless sock
        name = Native.sni_name(slot)
        sock.__sni_select(slot, name)
      rescue Exception => e
        sock.__alpn_record_error(e) if sock
      end
      nil
    end

    # The answer is left at 0, a rejection, unless the callback returns a
    # truthy value (see SSLSocket#__verify_select).
    def self.verify_dispatch(token, slot)
      sock = nil
      begin
        sock = ALPN_LOCK.synchronize { ALPN_SOCKETS[token] }
        return nil unless sock
        sock.__verify_select(slot)
      rescue Exception
        Native.vstore_set_result(slot, 0)
      end
      nil
    end

    # The same registry keeps an IO-like transport reachable for the
    # lifetime of its BIO. Never hold the registry lock across user code.
    def self.io_dispatch(token, slot)
      sock = ALPN_LOCK.synchronize { ALPN_SOCKETS[token] }
      sock.__io_transfer(slot) if sock
      nil
    end

    class SSLSocket
      # Not an IO: an ordinary object with the buffered surface mixed in and
      # the handle behind #to_io, exactly as CRuby has it.
      include OpenSSL::Buffering

      attr_reader :hostname
      # sysclose takes the socket with it when this is set, which is what
      # lets a caller hand the socket over and stop tracking it. CRuby's
      # unset default reads back nil where this one reads false: a statically
      # typed ivar has no third state to start in.
      attr_accessor :sync_close

      # An omitted context is a new one; an explicit nil is a TypeError, as CRuby's.
      def initialize(io, *contexts, sync_close: false)
        super()
        raise ArgumentError, "wrong number of arguments (given #{contexts.size + 1}, expected 1..2)" if contexts.size > 1
        @io = io
        @custom_io = !io.is_a?(IO)
        @event_writes = nil
        if @custom_io
          AlpnCallback.sp_ssl_set_io_dispatcher(SSL.method(:io_dispatch))
        end
        context = contexts.empty? ? SSLContext.new : contexts[0]
        unless context.is_a?(SSLContext)
          name = context.nil? ? "nil" : context.class
          raise TypeError, "wrong argument type #{name} (expected OpenSSL/SSL/CTX)"
        end
        @context = context
        # SNI can select another context, but SSL_set_SSL_CTX leaves the
        # connection's protocol and its retransmission timer in place.
        @dtls = context.proto_dtls
        @context.setup
        SSLContext.c_int_arg(SSLContext.integer_arg(@context.verify_depth)) unless @context.verify_depth.nil?
        @handle = -1
        @hostname = nil
        @hostname_bytes = ""
        @sync_close = sync_close
        @mtu = 0
        @alpn_token = 0
        @alpn_error = nil
        @alpn_slot = -1
      end

      # CRuby's: set the SNI and hostname-verification name, or nil to clear it.
      # Rejects embedded NUL bytes (ArgumentError) and empty or > 255-byte names
      # (SSLError, RFC 6066 TLSEXT_MAXLEN_host_name) where CRuby's writer does.
      def hostname=(host)
        if host.nil?
          @hostname = nil
          @hostname_bytes = ""
          return nil
        end
        s = OpenSSL.send(:comparison_string, host)
        raise ArgumentError, "string contains null byte" if s.include?("\0")
        raise SSLError, "ssl3 ext invalid servername" if s.empty? || s.bytesize > 255
        @hostname = s
        @hostname_bytes = s.dup
        host
      end

      def context
        @context
      end

      # CRuby's SSLSocket#to_io answers the underlying socket, and every
      # forwarder (fileno, addr, closed?) goes through it. IO.select uses it
      # to find the descriptor to wait on.
      def to_io
        @io
      end

      # CRuby's SocketForwarder#closed?: the underlying socket's. Net::SMTP
      # (Net::InternetMessageIO#closed?) asks it before sending QUIT.
      def closed?
        @io.closed?
      end

      def timeout
        @io.timeout if !@custom_io || @io.respond_to?(:timeout)
      end

      def timeout=(value)
        if @custom_io && !@io.respond_to?(:timeout=)
          raise NotImplementedError, "IO#timeout= is not available on this Ruby version"
        end
        @io.timeout = value
      end

      # CRuby forwards the socket options to the underlying socket
      # (OpenSSL::SSL::SocketForwarder)
      def setsockopt(level, optname, optval)
        @io.setsockopt(level, optname, optval)
        0
      end

      # Blocking, as CRuby's is, and driven the way CRuby drives it: one
      # handshake step at a time over a non-blocking descriptor, waiting on
      # the descriptor in between. The wait is IO.select's, which parks a
      # green thread and hands its OS worker back; a wait inside SSL_connect
      # would keep the worker in the kernel for as long as the peer is quiet,
      # and every other thread stopped at the next collection with it.
      def connect(timeout: self.timeout)
        deadline = operation_deadline(timeout)
        start_connect
        finish_handshake("SSL_connect", deadline)
      end

      # The server's #connect: the handshake on an accepted socket, with the
      # context's certificate and key, waiting the same way. A client that
      # connects and never sends its hello parks this thread, not a worker.
      def accept(timeout: self.timeout)
        deadline = operation_deadline(timeout)
        start_accept
        finish_handshake("SSL_accept", deadline)
      end

      # The server's #connect_nonblock, with the same answers and the same
      # resumption: the first call builds the connection and takes one step,
      # and each call after it takes one more.
      def accept_nonblock(exception: true)
        if @handle < 0
          start_accept
        else
          continue_handshake
        end
        case Native.want
        when 0
          clear_alpn_token unless @custom_io
          self
        when 1
          return :wait_readable unless exception
          raise SSLErrorWaitReadable, "read would block"
        when 2
          return :wait_writable unless exception
          raise SSLErrorWaitWritable, "write would block"
        else
          # The slot goes back here, not at sysclose: a server that rescues
          # a failed handshake closes the TCP socket and drops this object,
          # and on a public port failed handshakes are routine.
          reason = Native.last_error
          err = @alpn_error
          @alpn_error = nil
          clear_alpn_token
          if @handle >= 0
            NativeTLS.discard(@handle)
            @handle = -1
          end
          raise err, cause: err.cause if err
          raise SSLError, "SSL_accept returned an error: #{reason}"
        end
      end

      # Non-blocking connect: answers the SSLSocket once the handshake is
      # done, or :wait_readable / :wait_writable when it needs the descriptor
      # in that state, which is CRuby's contract for
      # connect_nonblock(exception: false).
      #
      # Call it again to resume. The first call builds the connection and
      # takes one step; every call after that takes one more, which is why the
      # handle is kept even though the handshake is unfinished -- there is
      # nowhere else to hold OpenSSL's half-done state.
      #
      # Unlike sysread_nonblock this DOES set O_NONBLOCK on the descriptor.
      # The handshake is the first thing on a connection, so there is no
      # earlier call to have set it, and leaving it blocking would put the
      # wait back in the kernel, which is the one thing this call exists to
      # avoid.
      def connect_nonblock(exception: true)
        if @handle < 0
          start_connect
        else
          continue_handshake
        end
        case Native.want
        when 0
          clear_alpn_token unless @custom_io
          self
        when 1
          return :wait_readable unless exception
          raise SSLErrorWaitReadable, "read would block"
        when 2
          return :wait_writable unless exception
          raise SSLErrorWaitWritable, "write would block"
        else
          # the handle goes as accept_nonblock's does: a shutdown of the
          # unfinished connection at sysclose left its error in the thread's
          # queue, which the next read of another socket took for its own
          reason = Native.last_error
          err = @alpn_error
          @alpn_error = nil
          clear_alpn_token
          if @handle >= 0
            NativeTLS.discard(@handle)
            @handle = -1
          end
          raise err, cause: err.cause if err
          raise SSLError, "SSL_connect returned an error: #{reason}"
        end
      end

      # The blocking pair waits the way #connect does: on the descriptor,
      # between non-blocking record-layer calls, so a peer that sends nothing
      # parks this thread rather than holding a worker in SSL_read. The
      # TLS reader keeps its historical nil on EOF or failure. DTLS reports
      # EOFError and SSLError separately, as CRuby's sysread does.
      def sysread(maxlen)
        raise SSLError, "not connected" if @handle < 0
        return "" if maxlen == 0
        deadline = operation_deadline(timeout)
        loop do
          s = read_nb_guarded(maxlen)
          unless s.empty?
            clear_alpn_token unless @custom_io
            return s
          end
          want = Native.want
          if want == 1 || want == 2
            wait_for_io(want, deadline)
          else
            finish_alpn_error
            if @dtls
              raise EOFError, "end of file reached" if want == 3
              raise SSLError, "SSL_read returned an error: #{Native.last_error}"
            end
            return nil
          end
        end
      end

      def syswrite(data)
        raise SSLError, "not connected" if @handle < 0
        return 0 if data.bytesize == 0
        deadline = operation_deadline(timeout)
        loop do
          n = write_nb_guarded(data, data.bytesize)
          if n > 0
            clear_alpn_token unless @custom_io
            return n
          end
          want = Native.want
          if want == 1 || want == 2
            # After WANT_WRITE or WANT_READ, SSL_write must retry the
            # same bytes. A new write could complete the abandoned record
            # and report its length as a successful write of different data.
            begin
              wait_for_io(want, deadline)
            rescue Exception
              discard_connection
              raise
            end
          else
            reason = Native.last_error
            finish_alpn_error
            raise SSLError, "SSL_write returned an error: #{reason}"
          end
        end
      end

      # One record-layer read that never blocks. The descriptor must already
      # be non-blocking -- CRuby says the same -- and this does not set it,
      # because the fd belongs to the IO the caller handed over.
      #
      # `exception: false` answers :wait_readable / :wait_writable instead of
      # raising, and nil at EOF, which is CRuby's contract for the same call.
      def sysread_nonblock(maxlen, exception: true)
        raise SSLError, "not connected" if @handle < 0
        return "" if maxlen == 0
        s = read_nb_guarded(maxlen)
        unless s.empty?
          clear_alpn_token unless @custom_io
          return s
        end
        case Native.want
        when 1
          return :wait_readable unless exception
          raise SSLErrorWaitReadable, "read would block"
        when 2
          return :wait_writable unless exception
          raise SSLErrorWaitWritable, "write would block"
        when 3
          finish_alpn_error
          return nil unless exception
          raise EOFError, "end of file reached"
        else
          reason = Native.last_error
          finish_alpn_error
          raise SSLError, "SSL_read returned an error: #{reason}"
        end
      end

      # The mirror of sysread_nonblock. A TLS write can need the socket to
      # become READABLE before it can write -- the peer's side of a
      # renegotiation -- so this raises the other class too, and a caller that
      # waits on the wrong direction waits forever.
      def syswrite_nonblock(data, exception: true)
        raise SSLError, "not connected" if @handle < 0
        s = data.to_s
        return 0 if s.empty?
        n = write_nb_guarded(s, s.bytesize)
        if n > 0
          clear_alpn_token unless @custom_io
          return n
        end
        case Native.want
        when 1
          return :wait_readable unless exception
          raise SSLErrorWaitReadable, "read would block"
        when 2
          return :wait_writable unless exception
          raise SSLErrorWaitWritable, "write would block"
        when 3
          finish_alpn_error
          raise EOFError, "end of file reached"
        else
          reason = Native.last_error
          finish_alpn_error
          raise SSLError, "SSL_write returned an error: #{reason}"
        end
      end

      # Bytes already decrypted and waiting inside the record layer. An event
      # loop that waits on the descriptor alone will not see these: a whole
      # record can arrive in one read, leaving the fd quiet while the
      # application still has data to take. CRuby has the same trap and the
      # same escape hatch.
      def pending
        @handle < 0 ? 0 : NativeTLS.pending(@handle)
      end

      # The socket goes with it under sync_close whether or not a handshake
      # ever finished, as in CRuby: SSLServer#accept closes a failed one
      # through this.
      def sysclose
        h = @handle >= 0 ? @handle : @alpn_slot
        @handle = -1
        @alpn_slot = -1
        begin
          NativeTLS.close(h) if h >= 0
        ensure
          clear_alpn_token
          @io.close if @sync_close && @io && !@io.closed?
        end
        nil
      end

      def peer_subject
        @handle < 0 ? "" : NativeTLS.peer_subject(@handle)
      end

      # CRuby's: the peer's certificate, the server's to a client and the
      # client's to a server that asked for one, or nil when the peer sent
      # none or there has been no handshake.
      def peer_cert
        return nil if @handle < 0
        der = NativeTLS.peer_cert(@handle)
        der.empty? ? nil : OpenSSL::X509::Certificate.new(der)
      end

      # CRuby's: the peer's certificate names hostname, or SSLError.
      def post_connection_check(hostname)
        if hostname.nil? || hostname.is_a?(Symbol) || hostname.is_a?(Integer)   # (CRuby asks it ascii_only?)
          raise NoMethodError, "undefined method 'ascii_only?' for #{hostname.nil? ? "nil" : "an instance of #{hostname.class}"}"
        end
        unless @handle >= 0 && NativeTLS.check_host(@handle, OpenSSL.send(:comparison_string, hostname)) == 1
          raise SSLError, "hostname \"#{hostname}\" does not match the server certificate"
        end
        true
      end

      # CRuby's: `length` bytes that both ends of the connection derive alike
      # from `label` and `context`, the RFC 5705 exporter (RFC 8446 7.5 under
      # TLS 1.3), which DTLS-SRTP and channel binding take their keys from. A
      # nil context is no context, which TLS 1.2 tells apart from "", and
      # TLS 1.3 does not. Before a handshake there is nothing to export from,
      # and the SSLError is CRuby's.
      def export_keying_material(label, length, context = nil)
        label = OpenSSL.send(:comparison_string, label)
        length = length.to_int
        raise ArgumentError, "negative string size (or size too big)" if length < 0
        bytes = context.nil? ? "" : OpenSSL.send(:comparison_string, context)
        raise SSLError, "SSL_export_keying_material" if @handle < 0
        out = NativeTLS.export_keying_material(@handle, label, length, bytes, context.nil? ? 0 : 1)
        raise SSLError, Native.last_error if out.empty?
        out.byteslice(1, out.bytesize - 1)
      end

      def ssl_version
        @handle < 0 ? "" : NativeTLS.version(@handle)
      end

      def cipher_name
        @handle < 0 ? "" : NativeTLS.cipher(@handle)
      end

      # CRuby's: [name, protocol version, bits, alg_bits] of the negotiated
      # cipher, nil before a handshake.
      def cipher
        return nil if @handle < 0
        name = NativeTLS.cipher(@handle)
        SSLContext.new.ciphers.each { |c| return c if c[0] == name }
        [name, NativeTLS.version(@handle), 0, 0]
      end

      def alpn_protocol
        return nil if @handle < 0
        s = NativeTLS.alpn_protocol(@handle)
        s.empty? ? nil : s
      end

      # Called from a guarded BIO frame. A transport can ask to wait in
      # either direction, even in the middle of a single SSL_read or write.
      def __io_transfer(slot)
        @alpn_slot = slot
        begin
          size = NativeTLS.io_size(slot)
          if size > 0
            result = @io.read_nonblock(size, "".b, exception: false)
            if result.is_a?(String)
              raise TypeError, "read_nonblock returned too much data" if result.bytesize > size
              NativeTLS.io_result(slot, result.bytesize, result)
            elsif result.nil?
              NativeTLS.io_result(slot, 0, "")
            elsif result == :wait_readable
              NativeTLS.io_result(slot, -1, "")
            elsif result == :wait_writable
              NativeTLS.io_result(slot, -2, "")
            else
              raise TypeError, "read_nonblock must return a String, nil, :wait_readable, or :wait_writable"
            end
          elsif size < 0
            bytes = NativeTLS.io_bytes(slot)
            if @event_writes
              @event_writes << bytes
              NativeTLS.io_result(slot, bytes.bytesize, "")
              return
            end
            written = @io.write_nonblock(bytes, exception: false)
            if written.is_a?(Integer)
              if written < 0 || written > -size
                raise TypeError, "write_nonblock wrote too much data"
              end
              NativeTLS.io_result(slot, written, "")
            elsif written == :wait_readable
              NativeTLS.io_result(slot, -1, "")
            elsif written == :wait_writable
              NativeTLS.io_result(slot, -2, "")
            else
              raise TypeError, "write_nonblock must return an Integer, :wait_readable, or :wait_writable"
            end
          end
        ensure
          @alpn_slot = -1
        end
        nil
      end

      def __alpn_record_error(err)
        @alpn_error ||= err
        nil
      end

      def __alpn_select(slot, wire)
        @alpn_slot = slot
        begin
          protos = SSLContext.decode_alpn(wire)
          cb = @context.alpn_select_cb
          return unless cb
          chosen = cb.call(protos)
          return if @alpn_slot < 0
          s = OpenSSL.send(:comparison_string, chosen)
          if s.empty? || s.bytesize > 255
            raise SSLError, "Selected protocol name must have length 1..255"
          end
          Native.alpn_select(slot, s)
        rescue Exception => e
          @alpn_error = e
        ensure
          @alpn_slot = -1
        end
        nil
      end

      # CRuby's ossl_ssl_verify_callback: the callback gets preverify_ok and
      # the store context, and its truthy answer accepts the certificate.
      def __verify_select(slot)
        cb = @context.verify_callback
        return unless cb
        ok = Native.vstore_ok(slot) == 1
        store = X509::StoreContext.new(slot)
        begin
          r = cb.call(ok, store)
        ensure
          store.__expire
        end
        Native.vstore_set_result(slot, r ? 1 : 0)
      end

      def __sni_select(slot, name)
        @alpn_slot = slot
        begin
          cb = @context.servername_cb
          unless cb
            Native.sni_keep(slot)
            return
          end
          chosen = cb.call([self, name])
          return if @alpn_slot < 0
          if chosen.nil? || chosen.equal?(@context)
            Native.sni_keep(slot)
          elsif chosen.is_a?(SSLContext)
            chosen.setup
            key = chosen.own_key
            raise ArgumentError, "private key is needed" if key && !key.private?
            chain = chosen.own_chain
            curve = key ? SSLContext.key_curve(key) : ""
            key_bytes = key ? SSLContext.key_bytes(key) : ""
            alpn_tok = chosen.alpn_select_cb ? @alpn_token : 0
            if NativeTLS.sni_switch(slot, chain, curve, key_bytes,
                                 chosen.accept_verify_mode, chosen.cert_store,
                                 chosen.proto_min, chosen.proto_max, alpn_tok,
                                 chosen.verify_callback.nil? || @alpn_token == 0 ? chosen.tuning : chosen.tuning + "v:#{@alpn_token}\n") == 1
              @context = chosen
            else
              raise SSLError, "SSL_accept returned an error: #{Native.last_error}"
            end
          else
            raise ArgumentError, "servername_cb must return an OpenSSL::SSL::SSLContext object or nil"
          end
        rescue Exception => e
          @alpn_error = e
        ensure
          @alpn_slot = -1
        end
        nil
      end

      private

      def operation_deadline(seconds)
        # TLS passes the interval to IO#wait_readable or #wait_writable.
        # DTLS first clamps it to the time left on the handshake timer.
        unless seconds
          if !@dtls && timeout == false
            raise TypeError, "can't convert false into time interval"
          end
          return -1.0
        end
        now = Process.clock_gettime(Process::CLOCK_MONOTONIC)
        interval = 0.0 + seconds
        if !@dtls && interval < 0.0
          raise ArgumentError, "time interval must not be negative"
        end
        interval > 0.0 ? now + interval : now
      end

      # A retransmission or a discarded datagram can wake a waiter without
      # advancing the operation. The caller keeps one deadline across retries.
      def wait_for_io(want, deadline, service_timer = true)
        dtls = service_timer && @dtls
        wait = dtls ? NativeTLS.event_timeout(@handle) : -1.0
        if deadline >= 0.0
          left = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
          left = 0.0 if left < 0.0
          wait = left if wait < 0.0 || left < wait
        end
        if @custom_io
          seconds = wait < 0.0 ? nil : wait
          ready = want == 1 ? @io.wait_readable(seconds) : @io.wait_writable(seconds)
          if !ready && !dtls
            direction = want == 1 ? "readable" : "writable"
            raise IO::TimeoutError, "Timed out while waiting to become #{direction}!"
          end
        elsif want == 1
          wait < 0.0 ? IO.select([@io]) : IO.select([@io], nil, nil, wait)
        else
          wait < 0.0 ? IO.select(nil, [@io]) : IO.select(nil, [@io], nil, wait)
        end
        if deadline >= 0.0 && Process.clock_gettime(Process::CLOCK_MONOTONIC) >= deadline
          direction = want == 1 ? "readable" : "writable"
          raise IO::TimeoutError, "Timed out while waiting to become #{direction}!"
        end
        if dtls
          @custom_io ? send_retransmissions(deadline) : drive_events
        end
        nil
      end

      # SSL_handle_events can succeed even if the BIO couldn't send a
      # retransmission. Collect its datagrams during a blocking operation
      # and flush them outside libssl, without starting another timer.
      # A caller driving #handle_events itself must never block here.
      def send_retransmissions(deadline)
        packets = []
        @event_writes = packets
        begin
          drive_events
        ensure
          @event_writes = nil
        end
        packets.each do |packet|
          loop do
            n = @io.write_nonblock(packet, exception: false)
            if n == :wait_writable
              wait_for_io(2, deadline, false)
            elsif n == :wait_readable
              wait_for_io(1, deadline, false)
            elsif n.is_a?(Integer) && n == packet.bytesize
              break
            else
              raise TypeError, "write_nonblock must write one complete datagram"
            end
          end
        end
        nil
      end

      # Retransmission can call the transport's writer. A Ruby exception
      # replayed after the guarded SSL call has already released the slot.
      def drive_events
        return if @handle < 0
        completed = false
        begin
          ok = NativeTLS.handle_events(@handle)
          completed = true
        ensure
          unless completed
            clear_alpn_token
            @handle = -1
          end
        end
        raise SSLError, Native.last_error if ok == 0
      end

      # Keep a custom transport registered through the close_notify write.
      def transport_fd
        @custom_io ? -@alpn_token : @io.fileno
      end

      # The client's certificate and key go with every connect, and OpenSSL
      # sends them only to a server that asks.
      def start_connect
        raise SSLError, "re-entrant TLS handshake" if @alpn_slot >= 0
        key = own_key
        verify = @context.checked_verify_mode == VERIFY_NONE ? 0 : 1
        verify_hostname = @context.verify_hostname ? 1 : 0
        verify_host = ""
        if @hostname
          # One private copy, so the checks and the native call read the same
          # bytes even if another thread changes @hostname in between.
          live = @hostname.dup
          if verify == 1 && verify_hostname == 1
            # OpenSSL reads a leading "." as "any subdomain"; CRuby's
            # verify_hostname matches no certificate for it.
            if live.empty? || live.include?("\0") || live.start_with?(".")
              raise SSLError, "SSL_connect returned an error: invalid hostname"
            end
            verify_host = live
          end
        end
        clear_alpn_token
        base_tuning = @context.tuning
        h = -1
        begin
          @alpn_token = (@custom_io || !@context.verify_callback.nil?) ? SSL.alpn_register(self) : 0
          tuning = base_tuning
          tuning += "v:#{@alpn_token}\n" unless @context.verify_callback.nil?
          h = NativeTLS.connect_nb(transport_fd, @hostname_bytes, verify_host,
                                verify, verify_hostname,
                                @context.cert_store, @context.own_chain,
                                key ? SSLContext.key_curve(key) : "", key ? SSLContext.key_bytes(key) : "",
                                @context.proto_min, @context.proto_max,
                                @context.alpn_protos_bytes, @mtu, tuning)
        rescue Exception
          clear_alpn_token
          raise
        end
        if h < 0
          clear_alpn_token
          raise SSLError, "SSL_connect returned an error: #{Native.last_error}"
        end
        @handle = h
      end

      def start_accept
        raise SSLError, "re-entrant TLS handshake" if @alpn_slot >= 0
        key = own_key
        chain = @context.own_chain
        curve = key ? SSLContext.key_curve(key) : ""
        key_bytes = key ? SSLContext.key_bytes(key) : ""
        @alpn_error = nil
        clear_alpn_token
        need_alpn = !@context.alpn_select_cb.nil?
        need_sni = !@context.servername_cb.nil?
        need_verify = !@context.verify_callback.nil? || need_sni
        base_tuning = @context.tuning
        h = -1
        begin
          @alpn_token = (@custom_io || need_alpn || need_sni || need_verify) ? SSL.alpn_register(self) : 0
          alpn_tok = need_alpn ? @alpn_token : 0
          sni_tok = need_sni ? @alpn_token : 0
          tuning = base_tuning
          tuning += "v:#{@alpn_token}\n" unless @context.verify_callback.nil?
          begin
            h = NativeTLS.accept_nb(transport_fd, chain, curve, key_bytes,
                                 @context.accept_verify_mode, @context.cert_store,
                                 @context.proto_min, @context.proto_max, alpn_tok, sni_tok,
                                 @mtu, tuning)
          ensure
            clear_alpn_token if h < 0
          end
        rescue Exception
          clear_alpn_token
          raise
        end
        if h < 0
          reason = Native.last_error
          err = @alpn_error
          @alpn_error = nil
          raise err, cause: err.cause if err
          raise SSLError, "SSL_accept returned an error: #{reason}"
        end
        @handle = h
      end

      def clear_alpn_token
        if @alpn_token != 0
          tok = @alpn_token
          @alpn_token = 0
          SSL.alpn_unregister(tok)
        end
      end

      def continue_handshake
        raise SSLError, "re-entrant TLS handshake" if @alpn_slot >= 0
        completed = false
        begin
          NativeTLS.handshake_cont(@handle)
          completed = true
        ensure
          unless completed
            clear_alpn_token
            @handle = -1
          end
        end
      end

      def read_nb_guarded(maxlen)
        return NativeTLS.read_nb(@handle, maxlen) if @alpn_token == 0
        ok = false
        begin
          s = NativeTLS.read_nb(@handle, maxlen)
          ok = true
          s
        ensure
          unless ok
            clear_alpn_token
            @handle = -1
          end
        end
      end

      def write_nb_guarded(data, len)
        return NativeTLS.write_nb(@handle, data, len) if @alpn_token == 0
        ok = false
        begin
          n = NativeTLS.write_nb(@handle, data, len)
          ok = true
          n
        ensure
          unless ok
            clear_alpn_token
            @handle = -1
          end
        end
      end

      def finish_alpn_error
        err = @alpn_error
        @alpn_error = nil
        clear_alpn_token if err || !@custom_io
        if err
          if @handle >= 0
            NativeTLS.discard(@handle)
            @handle = -1
          end
          raise err, cause: err.cause
        end
        nil
      end

      # A key without its private half raises here, CRuby's ArgumentError,
      # which CRuby raises at SSLSocket.new; a key that is not the
      # certificate's is the C's SSLError, as CRuby's is.
      def own_key
        key = @context.own_key
        raise ArgumentError, "private key is needed" if key && !key.private?
        key
      end

      def discard_connection
        clear_alpn_token
        if @handle >= 0
          NativeTLS.discard(@handle)
          @handle = -1
        end
      end

      # Both blocking handshakes, after their first step: wait on the
      # descriptor in the direction the last step asked for, then take the
      # next. A failure gives the slot back before it raises.
      def finish_handshake(what, deadline)
        # want is per OS thread, so it is read straight after the call that
        # set it: a loop back-edge is a preemption point, and a thread can
        # resume on another worker.
        want = Native.want
        begin
          until want == 0
            if want == 1 || want == 2
              wait_for_io(want, deadline)
            else
              reason = Native.last_error
              err = @alpn_error
              @alpn_error = nil
              raise err, cause: err.cause if err
              raise SSLError, "#{what} returned an error: #{reason}"
            end
            continue_handshake
            want = Native.want
          end
        rescue Exception
          discard_connection
          raise
        end
        clear_alpn_token unless @custom_io
        self
      end
    end

    # A connected UDP socket. Before the first handshake step there is no
    # native connection and hence no pending timer.
    class DTLSSocket < SSLSocket
      def initialize(io, context = SSLContext.dtls, sync_close: false)
        super(io, context, sync_close: sync_close)
      end

      # SSL_set_mtu belongs to the connection. The application controls
      # OP_NO_QUERY_MTU independently through SSLContext#options.
      def mtu=(value)
        number = value
        unless Integer === value || Float === value
          unless value.respond_to?(:to_int, true)
            raise TypeError, "no implicit conversion into Integer"
          end
          number = value.__send__(:to_int)
          unless Integer === number
            raise TypeError, "can't convert #{value.class} into Integer (#{value.class}#to_int gives #{number.class})"
          end
        end
        size = Native.long_arg(number)
        raise SSLError, "SSL_set_mtu" unless NativeTLS.set_mtu(@handle, size) == 1
        @mtu = size
        value
      end

      def srtp_profile
        return nil if @handle < 0
        name = NativeTLS.srtp_profile(@handle)
        name.empty? ? nil : name
      end

      def event_timeout
        return nil if @handle < 0
        seconds = NativeTLS.event_timeout(@handle)
        seconds < 0.0 ? nil : seconds
      end

      def handle_events
        drive_events
        nil
      end
    end

    # CRuby's SSLServer: a TCPServer whose accept answers an SSLSocket. The
    # handshake is made inside accept, as in CRuby, so a client that
    # connects and sends nothing holds the accept until it does. A server on
    # a public port sets start_immediately to false and bounds each
    # handshake itself, with SSLSocket#accept_nonblock and IO.select.
    # CRuby also sets the context's session_id_context here; a session does
    # not resume across two accepts in this package, so there is none.
    class SSLServer
      attr_accessor :start_immediately

      def initialize(svr, ctx)
        @svr = svr
        @ctx = ctx
        @start_immediately = true
      end

      def to_io
        @svr
      end

      def listen(backlog = Socket::SOMAXCONN)
        @svr.listen(backlog)
      end

      def shutdown(how = Socket::SHUT_RDWR)
        @svr.shutdown(how)
      end

      # The SSLSocket takes the accepted socket with it when it closes, and
      # a handshake that fails closes both before it raises. A context the
      # SSLSocket cannot be made with closes the accepted socket.
      def accept
        sock = @svr.accept
        begin
          ssl = SSLSocket.new(sock, @ctx)
        rescue Exception => e
          sock.close
          raise e
        end
        ssl.sync_close = true
        begin
          ssl.accept if @start_immediately
        rescue Exception => e
          ssl.close
          raise e
        end
        ssl
      end

      def close
        @svr.close
      end

      # CRuby's SocketForwarder, for the members a server reads.
      def addr
        @svr.addr
      end

      def fileno
        @svr.fileno
      end

      def closed?
        @svr.closed?
      end
    end
  end
end

# Reopened at the top level, under the path it was declared with: that is
# what makes it the native class rather than a second Store.
class OpenSSL::X509::Store
  # CRuby's, for a client that trusts a CA of its own rather than, or as well
  # as, the operating system's. The store keeps its own copy, so a
  # certificate dropped after this stays trusted.
  def add_cert(cert)
    if OpenSSL::Native.x509_store_add(self, cert.to_der) != 1
      raise OpenSSL::X509::StoreError, OpenSSL::Native.last_error
    end
    self
  end

  # Whether the store vouches for the certificate, by a chain built from the
  # store's certificates and those of `chain`. #error, #error_string and
  # #chain then tell of this verification; each is nil before the first.
  # CRuby's block, called for each certificate, is not here.
  def verify(cert, chain = nil)
    raise NotImplementedError, "OpenSSL::X509::Store#verify with a block is not supported" if block_given?
    leaf = cert.nil? ? "" : OpenSSL::X509::Certificate.__check(cert).to_der
    rc = OpenSSL::Native.x509_store_verify(self, leaf, OpenSSL::X509::Certificate.__pack(chain))
    raise OpenSSL::X509::StoreError, OpenSSL::Native.last_error if rc < 0
    rc == 1
  end

  def error
    code = OpenSSL::Native.x509_store_error(self)
    code < 0 ? nil : code
  end

  def error_string
    OpenSSL::Native.x509_store_error(self) < 0 ? nil : OpenSSL::Native.x509_store_error_string(self)
  end

  def chain
    return nil if OpenSSL::Native.x509_store_error(self) < 0
    OpenSSL::X509::Certificate.__unpack(OpenSSL::Native.x509_store_chain(self))
  end
end
