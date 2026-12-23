# OpenSSL::KDF.hkdf -- HKDF (RFC 5869) -- OpenSSL::KDF.scrypt (RFC 7914) and
# OpenSSL::KDF.pbkdf2_hmac / OpenSSL::PKCS5.pbkdf2_hmac -- PBKDF2 (RFC 8018),
# CRuby's spellings and keywords. HKDF uses the package's raw HMAC. PBKDF2 and
# scrypt use libcrypto directly.
module OpenSSL
  module KDF
    class KDFError < OpenSSLError
    end

    # Extract-then-expand, in one call as CRuby has it. `salt` is optional in
    # the RFC and defaults to a string of zeros the length of the hash; CRuby
    # requires the keyword, so an explicit "" gets the RFC's default here.
    #
    # The length ceiling is the RFC's: expand emits 255 hash-lengths at most,
    # because the counter it appends is one octet.
    def self.hkdf(ikm, salt:, info:, length:, hash:)
      # converted first, as CRuby does: a bad one raises TypeError even
      # beside a bad length
      ikm = OpenSSL.send(:comparison_string, ikm)
      salt = OpenSSL.send(:comparison_string, salt)
      info = OpenSSL.send(:comparison_string, info)
      algo = HMAC.algorithm(hash)
      hlen = Digest.length_of(algo)
      raise KDFError, "length must be positive" if length <= 0
      raise KDFError, "length exceeds #{255 * hlen} for #{algo}" if length > 255 * hlen

      prk = HMAC.digest(algo, salt.empty? ? "\0" * hlen : salt, ikm)

      blocks = []
      block = ""
      have = 0
      counter = 1
      while have < length
        block = HMAC.digest(algo, prk, block + info + counter.chr)
        blocks << block
        have += block.bytesize
        counter += 1
      end
      # ASCII-8BIT, as CRuby answers: this is keying material, and a caller
      # comparing it against bytes off a wire needs the tag to agree.
      blocks.join.byteslice(0, length).b
    end

    # PBKDF2 (RFC 8018), CRuby's keywords; `hash` is a name or a Digest. One
    # call into libcrypto: password hashing runs hundreds of thousands of
    # iterations, and a round trip through HMAC.digest for each allocates a
    # String and XORs it byte by byte.
    def self.pbkdf2_hmac(pass, salt:, iterations:, length:, hash:)
      pass = OpenSSL.send(:comparison_string, pass)
      salt = OpenSSL.send(:comparison_string, salt)
      algo = hash.is_a?(Digest) ? hash.name : OpenSSL.send(:comparison_string, hash)
      Native.pbkdf2(pass, salt, pbkdf2_int(iterations), pbkdf2_int(length), algo)
    end

    # scrypt (RFC 7914). CRuby's keyword for the cost is `N`, a constant's
    # name, which no parameter can have: the keywords are read from a Hash and
    # checked here, with the messages a method's own keywords would give.
    def self.scrypt(pass, **opts)
      names = [:salt, :N, :r, :p, :length]
      missing = names.reject { |name| opts.key?(name) }
      unless missing.empty?
        raise ArgumentError, "missing keyword#{"s" if missing.size > 1}: #{missing.map(&:inspect).join(", ")}"
      end
      unknown = opts.keys - names
      unless unknown.empty?
        raise ArgumentError, "unknown keyword#{"s" if unknown.size > 1}: #{unknown.map(&:inspect).join(", ")}"
      end

      pass = OpenSSL.send(:comparison_string, pass)
      salt = OpenSSL.send(:comparison_string, opts[:salt])
      # converted in this order, as CRuby does: the first bad one raises
      cost = scrypt_int(opts[:N])
      block = scrypt_int(opts[:r])
      parallel = scrypt_int(opts[:p])
      length = Native.long_arg(to_integer(opts[:length], "no implicit conversion from nil to integer"))
      Native.scrypt(pass, salt, cost, block, parallel, length)
    end

    def self.pbkdf2_int(value)
      Native.int_arg(to_integer(value, "no implicit conversion from nil to integer"))
    end
    private_class_method :pbkdf2_int

    def self.scrypt_int(value)
      Native.uint64_arg(to_integer(value, "no implicit conversion of nil into Integer"))
    end
    private_class_method :scrypt_int

    # An Integer or a Float as it is, another object by its to_int.
    def self.to_integer(value, nil_message)
      return value if ::Integer === value || ::Float === value
      raise TypeError, nil_message if value.nil?
      unless value.respond_to?(:to_int, true)
        kind = true.equal?(value) || false.equal?(value) ? value.inspect : value.class
        raise TypeError, "no implicit conversion of #{kind} into Integer"
      end
      converted = value.__send__(:to_int)
      unless ::Integer === converted
        raise TypeError, "can't convert #{value.class} to Integer (#{value.class}#to_int gives #{converted.class})"
      end
      converted
    end
    private_class_method :to_integer
  end

  # CRuby's older spelling of the same derivation: positional arguments, the
  # digest last.
  module PKCS5
    def self.pbkdf2_hmac(pass, salt, iter, keylen, digest)
      KDF.pbkdf2_hmac(pass, salt: salt, iterations: iter, length: keylen, hash: digest)
    end

    def self.pbkdf2_hmac_sha1(pass, salt, iter, keylen)
      KDF.pbkdf2_hmac(pass, salt: salt, iterations: iter, length: keylen, hash: "SHA1")
    end
  end
end
