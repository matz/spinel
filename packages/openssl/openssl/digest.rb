# OpenSSL::Digest and OpenSSL::HMAC -- the names a CRuby program writes for a
# hash or signature. SHA1/SHA256/SHA384/SHA512 and MD5 digests use the runtime
# streaming functions (lib/sp_crypto.c).
#
# The class-method forms (`OpenSSL::Digest::SHA256.hexdigest(data)`) and the
# object (`OpenSSL::Digest.new("SHA256")`, `OpenSSL::Digest::SHA256.new`)
# with update / << / digest / hexdigest / base64digest and their `!` forms /
# reset / digest_length / length / size / name / new / file / to_s / inspect /
# ==, and the class methods with the algorithm first
# (`OpenSSL::Digest.hexdigest("SHA256", data)`). All runtime hashes keep
# fixed-size incremental state rather than buffering input.
module OpenSSL
  # CRuby's base for everything in this namespace; SSLError and DigestError
  # both descend from it, so `rescue OpenSSL::OpenSSLError` catches either.
  class OpenSSLError < StandardError
  end

  class HMACError < OpenSSLError
  end

  module Crypto
    native_lib "openssl"
    native_func :sha256_hex,      [:string],          :cstring, "sp_crypto_sha256_hex"
    native_func :sha256_bin,      [:string],          :cbinstr, "sp_crypto_sha256_bin"
    native_func :sha384_hex,      [:string],          :cstring, "sp_crypto_sha384_hex"
    native_func :sha384_bin,      [:string],          :cbinstr, "sp_crypto_sha384_bin"
    native_func :sha512_hex,      [:string],          :cstring, "sp_crypto_sha512_hex"
    native_func :sha512_bin,      [:string],          :cbinstr, "sp_crypto_sha512_bin"
    native_func :sha1_hex,        [:string],          :cstring, "sp_crypto_sha1_hex"
    native_func :sha1_bin,        [:string],          :cbinstr, "sp_crypto_sha1_bin"
    native_func :md5_hex,         [:string],          :cstring, "sp_crypto_md5_hex"
    native_func :md5_bin,         [:string],          :cbinstr, "sp_crypto_md5_bin"
    native_func :sha256_b64,      [:string],          :cstring, "sp_crypto_sha256_b64"
    native_func :sha384_b64,      [:string],          :cstring, "sp_crypto_sha384_b64"
    native_func :sha512_b64,      [:string],          :cstring, "sp_crypto_sha512_b64"
    native_func :sha1_b64,        [:string],          :cstring, "sp_crypto_sha1_b64"
    native_func :md5_b64,         [:string],          :cstring, "sp_crypto_md5_b64"
    native_func :sha256_update,   [:string, :string], :cbinstr, "sp_crypto_sha256_update"
    native_func :sha256_final,    [:string],          :cbinstr, "sp_crypto_sha256_final"
    native_func :sha384_update,   [:string, :string], :cbinstr, "sp_crypto_sha384_update"
    native_func :sha384_final,    [:string],          :cbinstr, "sp_crypto_sha384_final"
    native_func :sha512_update,   [:string, :string], :cbinstr, "sp_crypto_sha512_update"
    native_func :sha512_final,    [:string],          :cbinstr, "sp_crypto_sha512_final"
    native_func :sha1_update,     [:string, :string], :cbinstr, "sp_crypto_sha1_update"
    native_func :sha1_final,      [:string],          :cbinstr, "sp_crypto_sha1_final"
    native_func :md5_update,      [:string, :string], :cbinstr, "sp_crypto_md5_update"
    native_func :md5_final,       [:string],          :cbinstr, "sp_crypto_md5_final"
    native_func :hmac_sha256_hex, [:string, :string], :cstring, "sp_crypto_hmac_sha256_hex"
    native_func :hmac_sha1_hex,   [:string, :string], :cstring, "sp_crypto_hmac_sha1_hex"
    native_func :hmac_sha256_bin, [:string, :string], :cbinstr, "sp_crypto_hmac_sha256_bin"
    native_func :hmac_sha1_bin,   [:string, :string], :cbinstr, "sp_crypto_hmac_sha1_bin"
    # The CSPRNG the runtime already carries, for Cipher#random_key /
    # #random_iv. Nothing here reaches libssl, so a key or an IV is drawn
    # from the same source `securerandom` uses rather than a second one.
    native_func :random_bin,      [:int],             :cbinstr, "sp_crypto_random_bin"
  end

  class Digest
    class DigestError < OpenSSLError
    end

    # The one-shot hash of `data` under algorithm `name` (as CRuby spells it,
    # any case), raw; the hashes the runtime carries, and DigestError for the
    # rest, the class CRuby raises for an unknown algorithm.
    def self.raw(name, data)
      bytes = OpenSSL.send(:comparison_string, data)
      case name.to_s.upcase
      when "SHA256" then Crypto.sha256_bin(bytes)
      when "SHA384" then Crypto.sha384_bin(bytes)
      when "SHA512" then Crypto.sha512_bin(bytes)
      when "SHA1"   then Crypto.sha1_bin(bytes)
      when "MD5"    then Crypto.md5_bin(bytes)
      else raise DigestError, "Unsupported digest algorithm (#{name}).: unknown object name"
      end
    end

    # The argument count of #digest and #hexdigest, checked as CRuby does.
    def self.arity(given)
      raise ArgumentError, "wrong number of arguments (given #{given}, expected 0..1)" if given > 1
    end

    def self.length_of(name)
      raise ArgumentError, "string contains null byte" if name.include?("\0")
      case name.to_s.upcase
      when "SHA256" then 32
      when "SHA1"   then 20
      when "MD5"    then 16
      when "SHA384" then 48
      when "SHA512" then 64
      else
        Native.digest_bytes(name, "")
        raise DigestError, "unsupported digest algorithm: #{name}"
      end
    end

    # The algorithm an argument names, upcased: a Digest object's own (what it
    # was fed does not count, and neither does a subclass's #name), or a
    # String's, converted as CRuby does it, so a Symbol, a class or nil raises
    # TypeError. An unknown name is reported as the caller spelled it.
    def self.algorithm(value)
      if value.is_a?(Digest)
        name = value.__send__(:algorithm_name)
      else
        name = OpenSSL.send(:comparison_string, value)
      end
      length_of(name)
      name.upcase
    end

    # The class-method forms name the algorithm first, except file, which
    # takes the path first; each subclass answers them for its own algorithm.
    # The data is converted before the object is made, as CRuby does it.
    def self.digest(name, data)
      bytes = OpenSSL.send(:comparison_string, data)
      new(name).digest(bytes)
    end

    def self.hexdigest(name, data)
      bytes = OpenSSL.send(:comparison_string, data)
      new(name).hexdigest(bytes)
    end

    def self.base64digest(name, data)
      bytes = OpenSSL.send(:comparison_string, data)
      new(name).base64digest(bytes)
    end
    def self.file(path, name)         = new(name).file(path)

    # All supported algorithms stream through fixed-size runtime C state.
    # Each update answers a new state String rather than mutating in place,
    # so dup/clone keep independent state at O(1) cost.
    def self.step(name, state, data)
      bytes = OpenSSL.send(:comparison_string, data)
      case name
      when "SHA256" then Crypto.sha256_update(state, bytes)
      when "SHA384" then Crypto.sha384_update(state, bytes)
      when "SHA512" then Crypto.sha512_update(state, bytes)
      when "SHA1"   then Crypto.sha1_update(state, bytes)
      else Crypto.md5_update(state, bytes)
      end
    end

    def self.finish(name, state)
      case name
      when "SHA256" then Crypto.sha256_final(state)
      when "SHA384" then Crypto.sha384_final(state)
      when "SHA512" then Crypto.sha512_final(state)
      when "SHA1"   then Crypto.sha1_final(state)
      else Crypto.md5_final(state)
      end
    end

    def initialize(name, data = nil)
      @name = Digest.algorithm(name)
      @state = String.new(encoding: Encoding::BINARY)
      update(data) unless data.nil?
    end

    def name = @name
    private def algorithm_name = @name
    def digest_length = Digest.length_of(@name)
    def block_length = (@name == "SHA384" || @name == "SHA512") ? 128 : 64

    def update(data)
      @state = Digest.step(@name, @state, data)
      self
    end
    alias << update

    def reset
      @state = String.new(encoding: Encoding::BINARY)
      self
    end

    # With `data`, the digest of `data` alone, and the object is reset. A nil
    # passed in is an argument, and raises; only a call with none reads the
    # object's state. A splat tells the two apart: a default that marks the
    # omission is compiled to a sentinel Symbol, which a caller can pass.
    def digest(*args)
      Digest.arity(args.size)
      return Digest.finish(@name, @state) if args.empty?
      reset
      Digest.raw(@name, args[0])
    end

    # unpack1("H*") answers a String, but only a numeric directive types the
    # call, so its answer is boxed; the interpolation types it. #to_s is
    # #hexdigest, and in a program that requires openssl every `x.to_s` on a
    # boxed receiver takes #to_s's type too.
    # Neither form goes through #digest, as CRuby's does not: a subclass's
    # own leaves #hexdigest (and #to_s) alone.
    def hexdigest(*args)
      Digest.arity(args.size)
      if args.empty?
        value = Digest.finish(@name, @state)
      else
        reset
        value = Digest.raw(@name, args[0])
      end
      "#{value.unpack1("H*")}"
    end

    # CRuby's takes a nil as no argument here, unlike the two above.
    def base64digest(data = nil) = [data ? digest(data) : digest].pack("m0")

    # The `!` forms answer the digest and reset the object.
    def digest!
      value = digest
      reset
      value
    end

    def hexdigest! = "#{digest!.unpack1("H*")}"
    def base64digest! = [digest!].pack("m0")

    alias length digest_length
    alias size digest_length

    # A fresh object for the same algorithm.
    def new = clone.reset

    def to_s = hexdigest
    def inspect = "#<#{self.class.name}: #{hexdigest}>"

    # Another digest object compares by its digest, anything with to_str by
    # the hex digest, and the rest is not equal.
    def ==(other)
      return digest == other.digest if other.is_a?(Digest)
      other.respond_to?(:to_str) && hexdigest == other.to_str
    end

    # Read 16 KiB at a time and feed into the incremental hash state.
    def file(name)
      File.open(name.respond_to?(:to_path) ? name.to_path : name, "rb") do |f|
        while (chunk = f.read(16_384))
          update(chunk)
        end
      end
      self
    end

    class SHA256 < Digest
      def initialize(data = nil) = super("SHA256", data)
      def self.hexdigest(data)    = Crypto.sha256_hex(OpenSSL.send(:comparison_string, data))
      def self.digest(data)       = Crypto.sha256_bin(OpenSSL.send(:comparison_string, data))
      def self.base64digest(data) = Crypto.sha256_b64(OpenSSL.send(:comparison_string, data))
      def self.file(name)         = new.file(name)
    end

    class SHA1 < Digest
      def initialize(data = nil) = super("SHA1", data)
      def self.hexdigest(data)    = Crypto.sha1_hex(OpenSSL.send(:comparison_string, data))
      def self.digest(data)       = Crypto.sha1_bin(OpenSSL.send(:comparison_string, data))
      def self.base64digest(data) = Crypto.sha1_b64(OpenSSL.send(:comparison_string, data))
      def self.file(name)         = new.file(name)
    end

    class SHA384 < Digest
      def initialize(data = nil) = super("SHA384", data)
      def self.hexdigest(data)    = Crypto.sha384_hex(OpenSSL.send(:comparison_string, data))
      def self.digest(data)       = Crypto.sha384_bin(OpenSSL.send(:comparison_string, data))
      def self.base64digest(data) = Crypto.sha384_b64(OpenSSL.send(:comparison_string, data))
      def self.file(name)         = new.file(name)
    end

    class SHA512 < Digest
      def initialize(data = nil) = super("SHA512", data)
      def self.hexdigest(data)    = Crypto.sha512_hex(OpenSSL.send(:comparison_string, data))
      def self.digest(data)       = Crypto.sha512_bin(OpenSSL.send(:comparison_string, data))
      def self.base64digest(data) = Crypto.sha512_b64(OpenSSL.send(:comparison_string, data))
      def self.file(name)         = new.file(name)
    end

    # A legacy hash, carried because Active Storage's direct upload checks a
    # blob by its MD5 (#4631). Not for new designs.
    class MD5 < Digest
      def initialize(data = nil) = super("MD5", data)
      def self.hexdigest(data)    = Crypto.md5_hex(OpenSSL.send(:comparison_string, data))
      def self.digest(data)       = Crypto.md5_bin(OpenSSL.send(:comparison_string, data))
      def self.base64digest(data) = Crypto.md5_b64(OpenSSL.send(:comparison_string, data))
      def self.file(name)         = new.file(name)
    end
  end

  # A class, as CRuby's is: the one-shot `HMAC.digest` / `HMAC.hexdigest`
  # below, and an instance a key is set on once and data fed to
  # (`OpenSSL::HMAC.new(key, "SHA256")`, `#update` / `#<<`, `#digest` /
  # `#hexdigest`), which Active Support's MessageVerifier and Action
  # Controller's CSRF token use, keying once and `dup`-ing per message.
  class HMAC
    # The algorithm is checked where the key is set, as CRuby checks it.
    # For every supported algorithm (SHA1, SHA256, SHA384, SHA512), the
    # padded key block is hashed here, once: the inner hash's state after
    # the key's block, and the outer one's. #update carries the inner state
    # on over the data, and #digest finishes it and runs the outer hash over
    # it from its own state -- two blocks for a short message instead of
    # four, as CRuby's HMAC context keeps them. #update answers a new state
    # String rather than mutating in place, so a `dup` never shares what it
    # goes on to add, and costs no rehash of the key.
    def initialize(key, digest)
      @algo = HMAC.algorithm(digest)
      unless @algo == "SHA256" || @algo == "SHA1" || @algo == "SHA384" || @algo == "SHA512"
        raise Digest::DigestError, "unsupported digest algorithm: #{digest}"
      end
      @key = OpenSSL.send(:comparison_string, key)
      block_size = (@algo == "SHA384" || @algo == "SHA512") ? 128 : 64
      block = @key.b
      block = Digest.raw(@algo, block) if block.bytesize > block_size
      block = block + ("\0" * (block_size - block.bytesize))
      empty = String.new(encoding: Encoding::BINARY)
      @inner_key = Digest.step(@algo, empty, pad(block, 0x36))
      @outer_key = Digest.step(@algo, empty, pad(block, 0x5c))
      @inner = @inner_key
    end

    # The key block XORed with ipad (0x36) or opad (0x5c).
    private def pad(block, byte)
      block.bytes.map { |b| b ^ byte }.pack("C*")
    end

    def update(data)
      data = OpenSSL.send(:comparison_string, data)
      @inner = Digest.step(@algo, @inner, data)
      self
    end

    def <<(data) = update(data)

    def digest = mac

    def hexdigest = "#{mac.unpack1("H*")}"
    def base64digest = [digest].pack("m0")

    # As CRuby: inspect and to_s show the MAC (never the key or the data),
    # and two HMAC objects are equal when their MACs are equal. Anything
    # that is not an HMAC is not equal, a String with the same hex included.
    # (CRuby's are aliases of this class's #hexdigest, so a subclass's own
    # #hexdigest does not change them; the interpolation types it a String)
    def inspect = "#{mac.unpack1("H*")}"
    alias to_s inspect

    def ==(other)
      return false unless HMAC === other
      mine = digest
      theirs = other.digest
      return false unless mine.bytesize == theirs.bytesize
      OpenSSL.fixed_length_secure_compare(mine, theirs)
    end

    def reset
      @inner = @inner_key
      self
    end

    # The MAC of what the object has been fed; #digest, #hexdigest and
    # #inspect all read it, so a subclass's own #digest changes none of the
    # others, as in CRuby.
    private def mac
      Digest.finish(@algo, Digest.step(@algo, @outer_key, Digest.finish(@algo, @inner)))
    end

    # CRuby takes the algorithm first, as a String or a Digest instance
    # (`OpenSSL::Digest.new("sha256")`, whose name is the algorithm), and
    # the runtime hashes and libcrypto's SHA384/SHA512 are here. An algorithm not
    # one of them raises DigestError -- the class CRuby raises, so
    # `rescue OpenSSL::Digest::DigestError` catches the same thing -- rather
    # than answering a hash from the wrong function. HMAC-MD5 is one of
    # those: CRuby has it, the runtime's crypto does not (its MD5 is the
    # digest alone).
    # The key and the data are converted here, key before algorithm before
    # data, as CRuby does it: a nil in a String-or-nil slot reaches the
    # runtime as NULL, which it reads as the empty String.
    def self.hexdigest(algo, key, data)
      key = OpenSSL.send(:comparison_string, key)
      algo = HMAC.algorithm(algo)
      data = OpenSSL.send(:comparison_string, data)
      case algo
      when "SHA256" then Crypto.hmac_sha256_hex(key, data)
      when "SHA1"   then Crypto.hmac_sha1_hex(key, data)
      when "SHA384", "SHA512" then platform_digest(algo, key, data).unpack1("H*")
      else raise Digest::DigestError, "unsupported digest algorithm: #{algo}"
      end
    end

    # The same MAC as its own bytes. `Digest::SHA256` has had both spellings
    # since this file was written; HMAC had only the hex one, which is the
    # half a human or a header reads.
    #
    # The raw half is what another primitive reads. HKDF (RFC 5869) is HMAC
    # over raw bytes twice, and a caller with only hex has to decode between
    # the two rounds -- a lossless detour with a chance to get the decode
    # wrong. The same is true of anything comparing a MAC to bytes off a
    # wire: a webhook signature, a JWT's HS256 half, an AWS SigV4 chain.
    #
    # Same algorithm set and the same refusal as `hexdigest`: whatever one
    # answers, the other answers.
    def self.digest(algo, key, data)
      key = OpenSSL.send(:comparison_string, key)
      algo = HMAC.algorithm(algo)
      data = OpenSSL.send(:comparison_string, data)
      case algo
      when "SHA256" then Crypto.hmac_sha256_bin(key, data)
      when "SHA1"   then Crypto.hmac_sha1_bin(key, data)
      when "SHA384", "SHA512" then platform_digest(algo, key, data)
      else raise Digest::DigestError, "unsupported digest algorithm: #{algo}"
      end
    end

    # The same MAC Base64-encoded, as Digest.base64digest encodes a digest.
    def self.base64digest(algo, key, data) = [digest(algo, key, data)].pack("m0")

    def self.algorithm(algo) = Digest.algorithm(algo)

    def self.platform_digest(algo, key, data)
      Native.hmac_bytes(algo, key, data)
    end
    private_class_method :platform_digest
  end
end
