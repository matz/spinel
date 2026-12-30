# OpenSSL::PKey::EC keeps its curve and key bytes in Ruby, with one-shot
# libcrypto calls. Group#order exposes a BN with exact Integer conversion;
# public_key exposes a Point with X9.62 octet encoding. Group#generator and
# single-scalar Point#mul use libcrypto. The raw-byte accessors and ECDH
# interface below retain their existing spellings.
#
# A key is its bytes, so nothing on the C side outlives a call: there is no
# handle to release and no slot to run out of, unlike the connection table
# SSLSocket holds. An abandoned key costs nothing.
module OpenSSL
  class BNError < OpenSSLError; end

  class BN
    def initialize(value, base = 10)
      base = radix(base)
      raise ArgumentError, "invalid argument" if value.nil?
      if value.is_a?(BN)
        @value = value.instance_variable_get(:@value) || 0
      elsif value.is_a?(Integer)
        @value = value
      else
        bytes = OpenSSL.send(:comparison_string, value)
        raise ArgumentError, "string contains null byte" if (base == 10 || base == 16) && bytes.include?("\0")
        @value = Native.bn_integer(bytes, base)
      end
    end
    def to_i = @value || 0

    def to_s(base = 10)
      Native.bn_string(@value || 0, radix(base))
    end

    def num_bits
      Native.bn_num_bits(@value || 0)
    end

    def num_bytes
      (num_bits + 7) / 8
    end

    def <=>(other)
      other = other.instance_variable_get(:@value) || 0 if other.is_a?(BN)
      raise TypeError, "Cannot convert into OpenSSL::BN" unless other.is_a?(Integer)
      Native.bn_compare(@value || 0, other)
    end

    def ==(other)
      if other.is_a?(BN)
        (@value || 0) == (other.instance_variable_get(:@value) || 0)
      elsif other.is_a?(Integer)
        (@value || 0) == other
      else
        false
      end
    end

    private

    # These inherited entry points would otherwise silently claim numeric
    # behavior outside this package's BN subset. send must refuse them too.
    def hash
      raise NoMethodError, "OpenSSL::BN#hash is unavailable"
      0 # The hash callback has an Integer result type, but never returns.
    end
    public :hash
    def eql?(other)
      raise NoMethodError, "OpenSSL::BN#eql? is unavailable"
      false # The eql? callback has a Boolean result type, but never returns.
    end

    # Numeric operations consult this private hook; coercion is unavailable.
    def coerce(other)
      raise NoMethodError, "OpenSSL::BN#coerce is unavailable"
      [0, 0] # The numeric callback expects a pair, but never returns.
    end

    def radix(base)
      base = base.__send__(:to_int) if !base.is_a?(Integer) && base.respond_to?(:to_int, true)
      raise TypeError, "no implicit conversion into Integer" unless base.is_a?(Integer)
      raise RangeError, "integer too big to convert to int" if base > 2147483647 || base < -2147483648
      base
    end
  end

  module PKey
    class PKeyError < OpenSSLError
    end

    ECError = PKeyError

    class EC
      class Group
        class Error < OpenSSLError; end
        def curve_name
          raise Error, "EC_GROUP is not initialized" if @curve_name.nil?
          @curve_name.dup
        end
        def order
          raise Error, "EC_GROUP is not initialized" if @curve_name.nil?
          BN.new(Native.ec_group_order(@curve_name))
        end
        def degree
          raise Error, "EC_GROUP is not initialized" if @curve_name.nil?
          Native.ec_group_degree(@curve_name)
        end
        def generator
          raise Error, "EC_GROUP is not initialized" if @curve_name.nil?
          bytes = Native.ec_point_mul(@curve_name, "".b, "1")
          raise Error, Native.last_error if bytes.empty?
          Point.new(self, bytes)
        end
        def initialize(curve)
          curve = curve.is_a?(Group) ? curve.curve_name : OpenSSL.send(:comparison_string, curve)
          raise ArgumentError, "string contains null byte" if curve.include?("\0")
          curve_name = Native.ec_curve_name(curve, 0).b
          raise Error, "unknown curve name" if curve_name.empty?
          @curve_name = curve_name
          nil
        end
      end

      class Point
        class Error < OpenSSLError; end
        def initialize(group, *values)
          raise ArgumentError, "wrong number of arguments (given #{values.length + 1}, expected 1..2)" if values.length > 1
          raise Error, "EC_POINT already initialized" unless @bytes.nil?
          if group.is_a?(Point)
            raise ArgumentError, "invalid second argument" unless values.empty?
            curve = group.instance_variable_get(:@curve_name)
            bytes = group.instance_variable_get(:@bytes)
            raise Error, "EC point is not initialized" if curve.nil? || bytes.nil?
          else
            raise TypeError, "expected an EC::Group" unless group.is_a?(Group)
            curve = group.instance_variable_get(:@curve_name)
            raise Group::Error, "EC group is not initialized" if curve.nil?
            input = values.empty? ? "\0".b : values[0]
            if input.is_a?(BN)
              input = Native.bn_string(input.instance_variable_get(:@value) || 0, 2)
              input = "\0".b if input.empty?
            end
            bytes = Native.ec_point_octets(curve, OpenSSL.send(:comparison_string, input), 4).b
            raise Error, Native.last_error if bytes.empty?
          end
          @curve_name = String.new(curve)
          @bytes = String.new(bytes)
          self
        end

        # The single-scalar form. Like #to_octet_string this keeps the
        # point at infinity as its one-byte X9.62 encoding.
        def mul(scalar)
          raise Error, "EC point is not initialized" if @curve_name.nil? || @bytes.nil?
          number = scalar.is_a?(BN) ? scalar.to_i : scalar
          raise TypeError, "Cannot convert into OpenSSL::BN" unless number.is_a?(::Integer)
          bytes = Native.ec_point_mul(@curve_name, @bytes, Native.bn_string(number, 10))
          raise Error, Native.last_error if bytes.empty?
          Point.new(Group.new(@curve_name), bytes)
        end

        def to_octet_string(form)
          raise Error, "EC point is not initialized" if @curve_name.nil? || @bytes.nil?
          code = case form
                 when :compressed then 2
                 when :uncompressed then 4
                 when :hybrid then 6
                 else
                   raise ArgumentError, "unsupported point conversion form #{form.inspect} " \
                                        "(expected :compressed, :uncompressed, or :hybrid)"
                 end
          bytes = Native.ec_point_octets(@curve_name, @bytes, code).b
          raise Error, Native.last_error if bytes.empty?
          bytes
        end

        def to_bn(form = :uncompressed)
          BN.new(to_octet_string(form), 2)
        end
      end

      # The curve is carried, not inferred: the byte lengths of both halves
      # follow from it, and a key whose curve is implicit has to be guessed at
      # from a length the moment two curves are in play.
      attr_reader :curve
      attr_reader :private_key_bytes
      attr_reader :public_key_bytes

      # CRuby's spelling, and CRuby's argument: the curve's name, "prime256v1"
      # for P-256. Whatever OBJ_txt2nid resolves works; anything else raises.
      def self.generate(curve)
        priv = Native.ec_generate(curve)
        raise ECError, Native.last_error if priv.empty?
        new(curve, priv)
      end

      # No CRuby spelling: CRuby reads a key from DER or PEM, which PKey.read
      # below does. The bytes are what a protocol stores -- a VAPID
      # application server key is exactly this scalar, base64url'd.
      def self.from_private_bytes(curve, bytes)
        new(curve, bytes)
      end

      # A public-only key: everything a verifier has. #verify_raw works on one,
      # and #dh_compute_key and #sign_raw raise, because there is no scalar to
      # do them with. The point is checked here rather than at first use, so a
      # peer key that is not on the curve is rejected where it arrives.
      def self.from_public_bytes(curve, bytes)
        new(curve, "", bytes)
      end

      # An empty private half means "public only"; the two are never both
      # absent, and the private one wins when both are given, since the public
      # half derives from it.
      # A single argument is a DER or PEM key, a curve name, or a Group; the
      # last two make CRuby's key with a group and neither half.
      def initialize(curve = nil, private_key_bytes = nil, public_key_bytes = "", point_conversion_form = 4, encoding_flags = 0)
        raise TypeError, "pkey already initialized" unless @curve.nil?
        if private_key_bytes.nil?
          if curve.nil?
            raise ArgumentError, "OpenSSL::PKey::EC.new cannot be called without arguments; pkeys are immutable with OpenSSL 3.0"
          end
          if curve.is_a?(Group)
            name = curve.instance_variable_get(:@curve_name)
            raise RuntimeError, "EC_GROUP is not initialized" if name.nil?
            return init_empty(name)
          end
          curve = OpenSSL.send(:comparison_string, curve)
          key = begin
            OpenSSL::PKey.read(curve)
          rescue PKeyError
            nil
          end
          if key.nil?
            name = Native.ec_curve_name(curve, 0)
            raise PKeyError, "invalid curve name" if name.empty? || curve.include?("\0")
            return init_empty(name)
          end
          unless key.is_a?(EC)
            type = key.is_a?(RSA) ? "rsaEncryption" : "ED25519"
            raise ECError, "incorrect pkey type: #{type}"
          end
          @curve = key.curve
          @point_conversion_form = key.instance_variable_get(:@point_conversion_form)
          @encoding_flags = key.instance_variable_get(:@encoding_flags)
          @private_key_bytes = key.private_key_bytes
          @public_key_bytes = key.public_key_bytes
          return
        end
        @curve = curve
        @point_conversion_form = point_conversion_form
        @encoding_flags = encoding_flags
        @private_key_bytes = private_key_bytes
        if private_key_bytes.empty?
          raise ECError, "a key needs a private scalar or public bytes" if public_key_bytes.empty?
          @public_key_bytes = public_key_bytes
          # The point is checked where it arrives, not at first use: an ECDSA
          # verify against something that is not on the curve must not be
          # reachable at all.
          if Native.ec_check_point(curve, public_key_bytes) != 1
            raise ECError, Native.last_error
          end
        else
          @public_key_bytes = Native.ec_public_bytes(curve, private_key_bytes)
          raise ECError, Native.last_error if @public_key_bytes.empty?
        end
      end

      # True for a key built from public bytes alone.
      def public_only?
        @private_key_bytes.empty?
      end

      # CRuby's predicates, and CRuby's aliases for them. A key made from a
      # curve name or a Group has neither half, and pkeys are immutable
      # (OpenSSL 3), so it stays so.
      def private?
        initialized!
        !@private_key_bytes.empty?
      end

      def public?
        initialized!
        !@public_key_bytes.empty?
      end

      alias private_key? private?
      alias public_key? public?

      def generate_key!
        immutable!
      end
      def group=(_value)
        immutable!
      end
      def private_key=(_value)
        immutable!
      end
      def public_key=(_value)
        immutable!
      end

      def private_key
        initialized!
        @private_key_bytes.empty? ? nil : BN.new(@private_key_bytes, 2)
      end

      def oid
        initialized!
        "id-ecPublicKey"
      end

      # CRuby's name; CRuby takes an EC::Point and this takes the same point's
      # uncompressed bytes. The answer is identical either way: the X
      # coordinate of the product, field-width, which is what CRuby returns
      # when no KDF is asked for.
      #
      # A peer key that is not a point on this curve raises rather than
      # answering: an ECDH against an off-curve point leaks the private scalar
      # to whoever chose it.
      def dh_compute_key(peer_public_bytes)
        need_private!("dh_compute_key")
        secret = Native.ec_dh(@curve, @private_key_bytes, peer_public_bytes)
        raise ECError, Native.last_error if secret.empty?
        secret
      end

      # ECDSA, as the raw `r || s` every JOSE and WebAuthn context means by a
      # signature -- two field-width integers, 64 bytes on P-256.
      #
      # NOT SPELLED #sign, and the difference is the point. CRuby's #sign
      # answers DER, and a DER signature is a perfectly well-formed String
      # that every JWT verifier rejects: keeping CRuby's name for bytes CRuby
      # does not produce would compile a CRuby program here and fail it
      # remotely, in someone else's stack, long after the call. The argument
      # shape IS CRuby's -- a digest name and the data, not a pre-computed
      # hash -- so a caller cannot accidentally sign something unhashed.
      def sign_raw(digest, data)
        need_private!("sign_raw")
        sig = Native.ecdsa_sign(@curve, @private_key_bytes, hash_of(digest, data), 0)
        raise ECError, Native.last_error if sig.empty?
        sig
      end

      # CRuby's #verify argument order, over the same raw signature. Answers
      # false for a signature that does not verify AND for one that is
      # malformed: a caller asking "is this good" must not be able to read
      # "the input was strange" as yes.
      def verify_raw(digest, signature, data)
        raise PKeyError, "EVP_DigestVerify: missing parameters" if empty_key?
        Native.ecdsa_verify(@curve, @public_key_bytes, hash_of(digest, data), signature, 0) == 1
      end

      def group
        initialized!
        Group.new(Native.ec_curve_name(@curve, 1))
      end

      def public_key
        initialized!
        @public_key_bytes.empty? ? nil : Point.new(group, @public_key_bytes)
      end

      def public_to_der = export_key(0)
      def private_to_der = export_key(1)
      def private_to_pem = export_key(2)

      # to_der, to_pem and export of a key with no public half; the other
      # keys are exported by public_to_der and private_to_der.
      def to_der = unsupported_export
      def to_pem = unsupported_export
      def export(*) = unsupported_export

      # The caller has already hashed the data; libcrypto owns DER encoding.
      def dsa_sign_asn1(digest)
        digest = OpenSSL.send(:comparison_string, digest)
        need_private!("dsa_sign_asn1")
        signature = Native.ecdsa_sign(@curve, @private_key_bytes, digest, 1)
        raise ECError, Native.last_error if signature.empty?
        signature
      end

      def dsa_verify_asn1(digest, signature)
        digest = OpenSSL.send(:comparison_string, digest)
        signature = OpenSSL.send(:comparison_string, signature)
        raise PKeyError, "EVP_PKEY_verify: missing parameters" if empty_key?
        result = Native.ecdsa_verify(@curve, @public_key_bytes, digest, signature, 1)
        raise PKeyError, "invalid DER signature" if result < 0
        result == 1
      end

      # CRuby's PKey#sign: ECDSA over the named digest of the data, answered
      # as the DER signature CRuby answers (sign_raw is JOSE's r || s), and
      # ArgumentError for a public-only key, as in CRuby. A nil digest is
      # OpenSSL's default for an EC key, SHA256.
      def sign(digest, data)
        raise ArgumentError, "private key is needed" if public_only?
        dsa_sign_asn1(hash_of(digest.nil? ? "SHA256" : digest, data))
      end

      # CRuby's PKey#verify over a DER signature: true or false, and
      # PKeyError for bytes that are not a DER signature at all, as CRuby's
      # EVP_DigestVerify raises. An empty signature is false, CRuby's
      # answer over OpenSSL 4 (over OpenSSL 3.0 it raises).
      def verify(digest, signature, data)
        hash = hash_of(digest.nil? ? "SHA256" : digest, data)
        signature = OpenSSL.send(:comparison_string, signature)
        raise PKeyError, "EVP_DigestVerify: missing parameters" if empty_key?
        !signature.empty? && dsa_verify_asn1(hash, signature)
      end

      private

      def unsupported_export
        initialized!
        raise PKeyError, "can't export - no public key set" if @public_key_bytes.empty?
        raise NotImplementedError, "this EC key exports through public_to_der, private_to_der and private_to_pem"
      end

      def export_key(format)
        initialized!
        if empty_key?
          raise PKeyError, "i2d_PUBKEY_bio: passed a null parameter" if format == 0
          raise PKeyError, "i2d_PKCS8PrivateKey_bio: error converting private key" if format == 1
          raise PKeyError, "PEM_write_bio_PKCS8PrivateKey: error converting private key"
        end
        need_private!("private export") if format != 0
        bytes = Native.ec_export(@curve, @private_key_bytes, @public_key_bytes,
                                 format, @point_conversion_form, @encoding_flags)
        raise ECError, Native.last_error if bytes.empty?
        bytes
      end

      def initialized!
        raise RuntimeError, "PKEY wasn't initialized!" if @curve.nil?
      end

      def immutable!
        raise PKeyError, "pkeys are immutable on OpenSSL 3.0"
      end

      def init_empty(name)
        @curve = name
        @point_conversion_form = 4
        @encoding_flags = 0
        @private_key_bytes = "".b
        @public_key_bytes = "".b
      end

      def empty_key? = @private_key_bytes.empty? && @public_key_bytes.empty?

      def need_private!(what)
        if empty_key?
          raise PKeyError, "EVP_PKEY_derive: missing private key" if what == "dh_compute_key"
          raise PKeyError, "EVP_PKEY_sign: missing private key" if what == "dsa_sign_asn1"
          raise PKeyError, "#{what} needs a private key; this key is empty"
        end
        raise ECError, "#{what} needs a private key; this one is public only" if public_only?
      end

      # The digest is named, as a String or Symbol, or given as an
      # OpenSSL::Digest, whose to_s is its hex digest rather than its name.
      def hash_of(digest, data)
        name = digest.is_a?(OpenSSL::Digest) ? digest.name : digest.to_s
        case name.upcase
        when "SHA256" then Digest::SHA256.digest(data)
        when "SHA384" then Digest::SHA384.digest(data)
        when "SHA512" then Digest::SHA512.digest(data)
        when "SHA1"   then Digest::SHA1.digest(data)
        else raise Digest::DigestError, "unsupported digest algorithm: #{digest}"
        end
      end

    end

    # CRuby's spelling, for EC, RSA and Ed25519 keys. A private EC key in PEM or DER,
    # SEC1 ("EC PRIVATE KEY") or PKCS#8 ("PRIVATE KEY", the form certbot
    # writes), answers a PKey::EC with both halves; a public key ("PUBLIC
    # KEY") answers one that is public only. The C reads the key and hands
    # back its curve and bytes, so the EC is the same object
    # EC.from_private_bytes builds. An RSA key, PKCS#1 or PKCS#8, private or
    # public, answers a PKey::RSA the same way. Ed25519 keys use PKey.
    #
    # Other key types raise a PKeyError. There is
    # no passphrase argument, so an encrypted PEM is a key that does not
    # parse.
    def self.read(data)
      blob = Native.pkey_read(data)
      raise PKeyError, Native.last_error if blob.empty?
      kind = blob.getbyte(0)
      return PKey.ed25519_from_read(blob) if kind >= 4
      return RSA.from_read(blob) if kind >= 2
      curve_len = blob.getbyte(1)
      curve = blob.byteslice(4, curve_len)
      bytes = blob.byteslice(4 + curve_len, blob.bytesize - 4 - curve_len)
      if blob.getbyte(0) == 1
        EC.new(curve, bytes, "", blob.getbyte(2), blob.getbyte(3))
      else
        EC.new(curve, "", bytes, blob.getbyte(2), blob.getbyte(3))
      end
    end

    # Raw Ed25519 seeds are copied, like keys imported through PKey.read.
    def self.new_raw_private_key(algorithm, bytes)
      algorithm = OpenSSL.send(:comparison_string, algorithm)
      raise ArgumentError, "string contains null byte" if algorithm.include?("\0")
      bytes = String.new(OpenSSL.send(:comparison_string, bytes))
      raise PKeyError, "unsupported raw private key algorithm" unless algorithm.upcase == "ED25519"
      raise PKeyError, "Ed25519 private key must be 32 bytes" unless bytes.bytesize == 32
      key = PKey.allocate
      key.instance_variable_set(:@seed, bytes)
      key
    end

    def self.new_raw_public_key(algorithm, bytes)
      algorithm = OpenSSL.send(:comparison_string, algorithm)
      raise ArgumentError, "string contains null byte" if algorithm.include?("\0")
      bytes = OpenSSL.send(:comparison_string, bytes).b
      raise PKeyError, "unsupported raw public key algorithm" unless algorithm.upcase == "ED25519"
      raise PKeyError, "Ed25519 public key must be 32 bytes" unless bytes.bytesize == 32
      key = PKey.allocate
      key.instance_variable_set(:@public_bytes, bytes)
      key
    end

    # An Ed25519 key: from a raw seed, which signs and verifies, or from
    # PKey.read, which also reads a public key (SubjectPublicKeyInfo, PEM or
    # DER) that only verifies. Other PKey algorithms use EC or RSA.
    class PKey
      def initialize
        raise TypeError, "PKey is an abstract class"
      end

      # Not CRuby's: PKey.read's answer for an Ed25519 key, 4 and the public
      # bytes or 5 and the seed.
      def self.ed25519_from_read(blob)
        key = PKey.allocate
        bytes = blob.byteslice(1, 32)
        if blob.getbyte(0) == 5
          key.instance_variable_set(:@seed, bytes)
        else
          key.instance_variable_set(:@public_bytes, bytes)
        end
        key
      end

      def oid
        raise RuntimeError, "PKey is not initialized" if @seed.nil? && @public_bytes.nil?
        "ED25519"
      end

      # CRuby's: the 32 public bytes, from a public key or from the seed.
      def raw_public_key
        return @public_bytes.dup unless @public_bytes.nil?
        raise RuntimeError, "PKey is not initialized" if @seed.nil?
        bytes = Native.ed25519_public(@seed)
        raise PKeyError, Native.last_error if bytes.empty?
        bytes
      end

      def sign(digest, data)
        raise PKeyError, "EVP_DigestSign: not a private key" if @seed.nil? && !@public_bytes.nil?
        raise RuntimeError, "PKey is not initialized" if @seed.nil?
        unless digest.nil? || digest.is_a?(OpenSSL::Digest)
          name = OpenSSL.send(:comparison_string, digest)
          raise ArgumentError, "string contains null byte" if name.include?("\0")
          Native.digest_bytes(name, "")
        end
        data = OpenSSL.send(:comparison_string, data)
        raise PKeyError, "Ed25519 does not accept a digest" unless digest.nil?
        signature = Native.ed25519_sign(@seed, data)
        raise PKeyError, Native.last_error if signature.empty?
        signature
      end

      def verify(digest, signature, data)
        raise RuntimeError, "PKEY wasn't initialized!" if @seed.nil? && @public_bytes.nil?
        md = 0
        unless nil.equal?(digest)
          if OpenSSL::Digest === digest
            raise RuntimeError, "Digest CTX wasn't initialized!" if nil.equal?(digest.instance_variable_get(:@state))
            name = digest.instance_variable_get(:@name)
          else
            name = String.new(OpenSSL.send(:comparison_string, digest))
          end
          raise ArgumentError, "string contains null byte" if name.include?("\0")
          md = Native.verify_digest(name)
        end
        begin
          signature = OpenSSL.send(:comparison_string, signature)
          data = OpenSSL.send(:comparison_string, data)
          result = if @seed.nil?
                     Native.ed25519_verify_public(@public_bytes, signature, data, md)
                   else
                     Native.ed25519_verify(@seed, signature, data, md)
                   end
          raise PKeyError, Native.last_error if result < 0
          result == 1
        ensure
          Native.verify_digest_free(md)
        end
      end
    end
  end
end

module OpenSSL
  module PKey
    # CRuby's openssl 4.0 has no class of its own here: RSAError is the
    # constant PKeyError, so `rescue OpenSSL::PKey::RSAError` and
    # `rescue OpenSSL::PKey::PKeyError` catch the same errors.
    RSAError = PKeyError

    # OpenSSL::PKey::RSA. RSA.new reads a key from PEM or DER as CRuby's
    # does. A public key is what a verifier holds, also built from the
    # modulus and exponent bytes, the halves a COSE key or a JWK names it by;
    # CRuby has no spelling for that, so that constructor has its own name, as
    # EC.from_public_bytes does. A private key holds its private half as
    # the PKCS#1 DER it was read into, the CRT components the C reads back
    # for each signature; nothing on the C side outlives the call. Signing
    # and verifying use CRuby's names and arguments, and answer what CRuby
    # answers.
    class RSA
      attr_reader :n_bytes
      attr_reader :e_bytes

      def self.from_public_components(n_bytes, e_bytes) = build(n_bytes, e_bytes, "")

      # Not CRuby's: PKey.read's answer for an RSA key, a byte for the half
      # (3 private, 2 public), the modulus and the exponent each after a
      # 4-byte length, and for a private key its PKCS#1 DER.
      def self.from_read(blob)
        nl = blob.byteslice(1, 4).unpack1("N")
        n = blob.byteslice(5, nl)
        el = blob.byteslice(5 + nl, 4).unpack1("N")
        e = blob.byteslice(9 + nl, el)
        at = 9 + nl + el
        der = blob.getbyte(0) == 3 ? blob.byteslice(at, blob.bytesize - at) : ""
        build(n, e, der)
      end

      # Not CRuby's: a key over its components, without reading anything.
      def self.build(n_bytes, e_bytes, private_der)
        key = allocate
        key.send(:components!, n_bytes, e_bytes, private_der)
        key
      end

      # CRuby's: RSA.new(bits[, exponent]) generates a key, as RSA.generate
      # does. Otherwise a key read from PEM or DER -- SubjectPublicKeyInfo,
      # PKCS#1 (RSA PUBLIC KEY or RSA PRIVATE KEY) or PKCS#8. A bare PKCS#1
      # public key is read here rather than by PKey.read, which takes its DER
      # for a DH parameter set, as CRuby's does. Another kind of key, or
      # bytes that are no key, raise PKeyError with CRuby's messages.
      def initialize(source, *rest)
        raise ArgumentError, "wrong number of arguments (given #{rest.size + 1}, expected 1..2)" if rest.size > 1
        if source.is_a?(Integer)
          key = rest.empty? ? RSA.generate(source) : RSA.generate(source, rest[0])
          components!(key.n_bytes, key.e_bytes, key.to_der)
          return
        end
        raise ArgumentError, "wrong number of arguments (given 2, expected 1)" unless rest.empty?
        source = OpenSSL.send(:comparison_string, source)
        blob = Native.pkey_read(source)
        if blob.empty?
          key = RSA.pkcs1_public(source)
          raise PKeyError, "Neither PUB key nor PRIV key" if key.nil?
        else
          kind = blob.getbyte(0)
          raise PKeyError, "incorrect pkey type: id-ecPublicKey" if kind < 2
          raise PKeyError, "incorrect pkey type: ED25519" if kind >= 4
          key = RSA.from_read(blob)
        end
        components!(key.n_bytes, key.e_bytes, key.private? ? key.to_der : "")
      end

      # CRuby's: a new private key of the given size, over the public
      # exponent 65537 unless another is given. PKeyError for a size or an
      # exponent OpenSSL refuses.
      def self.generate(bits, exponent = 65537)
        raise TypeError, "no implicit conversion of #{bits.class} into Integer" unless bits.is_a?(Integer)
        unless exponent.is_a?(Integer)
          raise TypeError, "no implicit conversion of #{exponent.class} into Integer" if exponent.is_a?(Float) || exponent.is_a?(String)
          raise PKeyError, "EVP_PKEY_CTX_ctrl_str(ctx, \"rsa_keygen_pubexp\", \"#{exponent}\")"
        end
        der = Native.rsa_generate(bits, exponent.to_s)
        raise PKeyError, Native.last_error if der.empty?
        read = Native.pkey_read(der)
        raise PKeyError, Native.last_error if read.empty?
        from_read(read)
      end

      # Not CRuby's: an RSAPublicKey SEQUENCE { modulus, publicExponent }
      # read into a key, or nil for anything else.
      def self.pkcs1_public(der)
        node = begin
          ASN1.decode(der)
        rescue ASN1::ASN1Error, NotImplementedError
          nil   # no DER, or a node ASN1.decode does not read: not this key
        end
        return nil unless node.is_a?(ASN1::Sequence)
        parts = node.value
        return nil unless parts.size == 2 && parts[0].is_a?(ASN1::Integer) && parts[1].is_a?(ASN1::Integer)
        n = parts[0].value
        e = parts[1].value
        return nil if n.to_i <= 0 || e.to_i <= 0
        build(n.to_s(2), e.to_s(2), "")
      end

      # Not CRuby's: sets the components; RSA.new and RSA.build go through it.
      def components!(n_bytes, e_bytes, private_der)
        raise PKeyError, "an RSA public key needs a modulus and an exponent" if n_bytes.empty? || e_bytes.empty?
        @n_bytes = n_bytes
        @e_bytes = e_bytes
        @private_der = private_der
      end
      private :components!

      # CRuby's readers, each an OpenSSL::BN. A public key holds the modulus
      # and the exponent; the others are nil.
      def n = BN.new(@n_bytes, 2)
      def e = BN.new(@e_bytes, 2)
      def d = private_component(3)
      def p = private_component(4)
      def q = private_component(5)
      def dmp1 = private_component(6)
      def dmq1 = private_component(7)
      def iqmp = private_component(8)

      def public?
        true
      end

      def private?
        !@private_der.empty?
      end

      # CRuby's: the public half, as a key of its own, over copies of the
      # modulus and exponent, so changing the one it answers leaves this
      # key's verifying half alone.
      def public_key
        RSA.build(@n_bytes.dup, @e_bytes.dup, "")
      end

      # CRuby's: a private key as its PKCS#1 DER, the RSA PRIVATE KEY form,
      # and a public one as the SubjectPublicKeyInfo DER a PUBLIC KEY PEM
      # holds.
      def to_der
        return @private_der.dup if private?
        der = Native.rsa_public_der(@n_bytes, @e_bytes)
        raise PKeyError, Native.last_error if der.empty?
        der
      end

      def to_pem(cipher = nil, password = nil)
        raise NotImplementedError, "encrypted RSA export" unless cipher.nil? && password.nil?
        pem(private? ? "RSA PRIVATE KEY" : "PUBLIC KEY", to_der)
      end

      def export(cipher = nil, password = nil) = to_pem(cipher, password)
      def to_s(cipher = nil, password = nil) = to_pem(cipher, password)
      def public_to_der = public_key.to_der
      def public_to_pem = pem("PUBLIC KEY", public_to_der)

      def pem(label, der)
        # 48 bytes per line give 64 Base64 characters.
        "-----BEGIN #{label}-----\n#{[der].pack("m48")}-----END #{label}-----\n".b
      end
      private :pem

      # PKCS#1 v1.5 over the named digest of the data, as CRuby's PKey#sign:
      # ArgumentError without the private half, and DigestError for an
      # algorithm OpenSSL does not know.
      def sign(digest, data)
        rsa_sign(digest_name(digest), data, 0, "", 0)
      end

      # PSS with MGF1, both keywords required, as in CRuby. salt_length is
      # :digest (the digest's length), :max (the most that fits) or an
      # Integer; anything else is CRuby's TypeError.
      def sign_pss(digest, data, salt_length:, mgf1_hash:)
        salt = case salt_length
               when :digest then -1 # RSA_PSS_SALTLEN_DIGEST
               when :max then -3    # RSA_PSS_SALTLEN_MAX
               when Integer then salt_length
               else raise TypeError, "no implicit conversion of #{salt_length.class} into Integer"
               end
        rsa_sign(digest_name(digest), data, 1, digest_name(mgf1_hash), salt)
      end

      # PKCS#1 v1.5 over the named digest of the data: true or false, and
      # DigestError for an algorithm OpenSSL does not know, as in CRuby.
      def verify(digest, signature, data)
        md = digest_name(digest)
        answer(Native.rsa_verify(@n_bytes, @e_bytes, md, data, signature, 0, md, 0), md, md)
      end

      # PSS with MGF1. Both keywords are required, as in CRuby. salt_length
      # is :auto (read from the signature), :digest (the digest's length) or
      # an Integer; anything else is CRuby's TypeError.
      def verify_pss(digest, signature, data, salt_length:, mgf1_hash:)
        salt = case salt_length
               when :auto then -2   # RSA_PSS_SALTLEN_AUTO
               when :digest then -1 # RSA_PSS_SALTLEN_DIGEST
               when Integer then salt_length
               else raise TypeError, "no implicit conversion of #{salt_length.class} into Integer"
               end
        md = digest_name(digest)
        mgf1 = digest_name(mgf1_hash)
        answer(Native.rsa_verify(@n_bytes, @e_bytes, md, data, signature, 1, mgf1, salt), md, mgf1)
      end

      private

      # The i-th INTEGER of the PKCS#1 RSAPrivateKey the key holds (1 n, 2 e,
      # 3 d, 4 p, 5 q, 6 dmp1, 7 dmq1, 8 iqmp), or nil for a public key.
      def private_component(i)
        return nil unless private?
        BN.new(ASN1.decode(@private_der).value[i].value)
      end

      # CRuby takes the algorithm as its name or as an OpenSSL::Digest.
      def digest_name(digest)
        digest.is_a?(OpenSSL::Digest) ? digest.name : digest.to_s
      end

      def rsa_sign(md, data, pss, mgf1, salt)
        raise ArgumentError, "private key is needed" unless private?
        sig = Native.rsa_sign(@private_der, md, data, pss, mgf1, salt)
        if sig.empty?
          why = Native.last_error
          raise OpenSSL::Digest::DigestError, why if why.start_with?("unsupported digest algorithm")
          raise PKeyError, why
        end
        sig
      end

      # The native call answers 1 for a good signature, 0 for a bad one, -1
      # when the digest name resolves to nothing and -2 for the MGF1 one.
      def answer(rc, md, mgf1)
        raise OpenSSL::Digest::DigestError, "unsupported digest algorithm: #{md}" if rc == -1
        raise OpenSSL::Digest::DigestError, "unsupported digest algorithm: #{mgf1}" if rc == -2
        rc == 1
      end
    end
  end
end
