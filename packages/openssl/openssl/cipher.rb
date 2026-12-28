# OpenSSL::Cipher -- CRuby's stateful object, over stateless C.
#
# The object a program writes is CRuby's, because that is what applications
# really write:
#
#   c = OpenSSL::Cipher.new("aes-128-gcm")
#   c.encrypt; c.key = k; c.iv = n; c.auth_data = ad
#   ct = c.update(plaintext) + c.final
#   tag = c.auth_tag
#
# The input is held as ordinary ivars over stateless C (#4221). Each update
# XORs its bytes with a private GCM keystream, the encryption of zero bytes.
# Growing that cache geometrically makes the total work linear in the input.
# The counter-mode transform is the same in either direction and uses the
# native call's IV handling. Input and keystream remain buffered, not bounded
# in memory. There is no EVP context to free, handle table, or new verdict path.
# Final still makes one whole-message call; aes_gcm_decrypt checks the tag
# before the operation succeeds. As in CRuby, plaintext returned by update is
# unauthenticated until then. The keystream is cleared even if final rejects.
#
# Counter mode (aes-128-ctr, aes-192-ctr, aes-256-ctr) keeps the same shape
# with no tag and nothing buffered: an update is one native call that takes
# the IV the message started from and the number of bytes already answered,
# so the C reaches the right counter block and keystream byte itself. #final
# answers "" and, as in CRuby, does not end the stream. Setting the key or
# calling #encrypt / #decrypt re-initialises the context as CRuby's EVP call
# does: the counter carries on from the next whole block and the key has to
# be set again before an update.
#
# THE ALGORITHM SET IS aes-128-gcm, aes-256-gcm AND aes-{128,192,256}-ctr,
# and any other name raises.
# Cipher.new's argument is an algorithm chosen by a runtime string, which
# openssl/digest.rb refuses for Digest -- "an algorithm chosen by a runtime
# string cannot resolve to a C function at compile time". The two are the same
# rule seen from both sides: EVP_get_cipherbyname is ONE C entry point that
# resolves the whole family, where sp_crypto's digests are one C function per
# algorithm. That is also why the set is a list rather than whatever EVP
# knows: a mode nothing here has run against vectors must not start working by
# accident. Widen it when something real needs a mode, with vectors.
module OpenSSL
  class Cipher
    class CipherError < OpenSSLError
    end

    class AuthTagError < ::OpenSSL::Cipher::CipherError
    end

    # name => [key bytes, iv bytes, OpenSSL's name]. GCM's 12-byte IV is the
    # one every protocol that names AES-GCM uses; another length is accepted,
    # since GCM defines them, but this is what #random_iv answers. #name
    # returns OpenSSL's spelling, as CRuby does, which is not always the
    # upcased key (ChaCha20-Poly1305).
    CIPHERS = {
      "aes-128-gcm" => [16, 12, "AES-128-GCM", 1],
      "aes-256-gcm" => [32, 12, "AES-256-GCM", 1],
      "aes-128-ctr" => [16, 16, "AES-128-CTR", 1],
      "aes-192-ctr" => [24, 16, "AES-192-CTR", 1],
      "aes-256-ctr" => [32, 16, "AES-256-CTR", 1],
      "aes-128-cbc" => [16, 16, "AES-128-CBC", 16],
      "aes-192-cbc" => [24, 16, "AES-192-CBC", 16],
      "aes-256-cbc" => [32, 16, "AES-256-CBC", 16],
    }

    # [s].join copies a String's bytes without running a subclass's dup or to_s,
    # so what's returned here can't change what the object keeps.
    def name = [CIPHERS[@name][2]].join

    def initialize(name)
      @name = [name.to_s].join.downcase
      unless CIPHERS.key?(@name)
        raise ::OpenSSL::Cipher::CipherError,
              "unsupported cipher: #{name} (this package has #{CIPHERS.keys.join(", ")})"
      end
      @encrypting = true
      @direction_set = false
      @key = ""
      @iv = ""
      @iv_len = nil
      @auth_data = ""
      @parts = []
      @emitted = 0
      @keystream = ""
      @auth_tag = ""
      @expected_tag = ""
      @done = false
      @ctr = @name.end_with?("-ctr")
      @cbc = @name.end_with?("-cbc")
      @aead = !@ctr && !@cbc
      @key_set = false
      @padding = 1
      @cbc_buf = String.new(encoding: Encoding::BINARY)
      @cbc_iv = ""
    end

    # CRuby returns self from both, so `c.encrypt; ...` and `c.encrypt.key = k`
    # both work.
    def encrypt
      @encrypting = true
      @direction_set = true
      if @ctr
        reinit
      elsif @cbc
        cbc_reset
        @key_set = false
      end
      self
    end

    def decrypt
      @encrypting = false
      @direction_set = true
      if @ctr
        reinit
      elsif @cbc
        cbc_reset
        @key_set = false
      end
      self
    end

    def reset
      if @ctr
        @emitted = 0
      elsif @cbc
        cbc_reset
      else
        @auth_data = ""
        restart
      end
      self
    end

    def key_len = CIPHERS[@name][0]
    # the iv length #iv= takes: the cipher's own (12 for GCM) unless the
    # program set another with #iv_len=, as CRuby's GCM takes any
    def iv_len  = @iv_len || CIPHERS[@name][1]
    def block_size = CIPHERS[@name][3]

    def padding=(pad)
      @padding = pad.to_int == 0 ? 0 : 1
      pad
    end

    def authenticated?
      raise RuntimeError, "Cipher not initialized!" if @name.nil?
      @aead
    end

    def iv_len=(n)
      raise ::OpenSSL::Cipher::CipherError, "cipher does not support AEAD" unless @aead
      len = n.to_int
      raise ArgumentError, "iv_len must be positive" unless len > 0
      @iv_len = len
      n
    end

    # A key or an iv of the wrong length is CRuby's ArgumentError, with its
    # message ("key must be 16 bytes"), not a CipherError.
    def key=(k)
      k = OpenSSL.send(:comparison_string, k)
      raise ArgumentError, "key must be #{key_len} bytes" unless k.bytesize == key_len
      @key = [k].join
      if @ctr
        reinit
        @key_set = true
      elsif @cbc
        cbc_reset
        @key_set = true
      else
        restart
      end
      k
    end

    def iv=(v)
      v = OpenSSL.send(:comparison_string, v)
      raise ArgumentError, "iv must be #{iv_len} bytes" unless v.bytesize == iv_len
      @iv = [v].join
      if @ctr
        @emitted = 0
      elsif @cbc
        cbc_reset
      else
        @auth_data = ""
        restart
      end
      v
    end

    # CTR's re-initialisation without an IV, as EVP_CipherInit_ex does it for
    # a key or a direction: the counter goes on from the block after the last
    # one any keystream came from, and the key is unset until it is given.
    private def reinit
      @emitted = (@emitted + 15) / 16 * 16
      @key_set = false
    end

    # Setting the key or the iv starts a new message, as CRuby's EVP re-init
    # does: the input updates gave before it is no part of the message final
    # seals, whose bytes they already returned under the old setting, and a
    # cipher final used up takes a new one the same way.
    private def restart
      @parts = []
      @emitted = 0
      @keystream = ""
      @done = false
    end

    # Covered by the tag, absent from the output.
    def auth_data=(a)
      a = OpenSSL.send(:comparison_string, a)
      raise ::OpenSSL::Cipher::CipherError, "AEAD not supported by this cipher" unless @aead
      @auth_data = [a].join
      a
    end

    # The tag to check, on the decrypt side. CRuby takes it before #final,
    # because #final is what verifies it.
    def auth_tag=(t)
      t = OpenSSL.send(:comparison_string, t)
      raise ::OpenSSL::Cipher::CipherError, "authentication tag not supported by this cipher" unless @aead
      # an encrypting cipher makes its tag, and takes none; one with no direction yet takes it
      raise ::OpenSSL::Cipher::CipherError, "unable to set AEAD tag: tag not needed" if @direction_set && @encrypting
      # OpenSSL takes a GCM tag of 1 to 16 bytes (CRuby's two messages)
      raise ::OpenSSL::Cipher::CipherError, "unable to set AEAD tag: invalid tag" if t.bytesize == 0
      raise ::OpenSSL::Cipher::CipherError, "unable to set AEAD tag: failed to get parameter" if t.bytesize > 16
      @expected_tag = [t].join
      t
    end

    def random_key
      self.key = Crypto.random_bin(key_len)
    end

    def random_iv
      self.iv = Crypto.random_bin(iv_len)
    end

    # Keep the bytes consumed by each call, even if the caller changes its input.
    def update(data)
      return ctr_update(data) if @ctr
      return cbc_update(data) if @cbc
      raise ::OpenSSL::Cipher::CipherError, "cipher already finished" if @done
      part = [data].join
      needed = @emitted + part.bytesize
      if needed > @keystream.bytesize || @keystream.empty?
        # The one-shot native update takes an int length.
        length = [needed, [2 * @keystream.bytesize, 2_147_483_647].min].max
        zeros = "\0" * length
        out = Native.aes_gcm_encrypt(@name, @key, @iv, @auth_data, zeros)
        raise ::OpenSSL::Cipher::CipherError, reason("AES-GCM update failed") if out.empty?
        @keystream = out.byteslice(0, length)
      end
      chunk = String.new(encoding: Encoding::BINARY)
      i = 0
      while i < part.bytesize
        chunk << (part.getbyte(i) ^ @keystream.getbyte(@emitted + i))
        i += 1
      end
      @parts << part
      @emitted = needed
      chunk
    end

    # The whole operation, in one C call.
    def final
      if @ctr
        raise ::OpenSSL::Cipher::CipherError, "key not set" unless @key_set
        return String.new(encoding: Encoding::BINARY)
      end
      return cbc_final if @cbc
      raise ::OpenSSL::Cipher::CipherError, "cipher already finished" if @done
      raise ::OpenSSL::Cipher::CipherError, "key not set" if @key.empty?
      raise ::OpenSSL::Cipher::CipherError, "iv not set" if @iv.empty?
      @done = true
      @keystream = ""
      data = @parts.join

      if @encrypting
        # Encrypt needs no status byte: the answer always carries a 16-byte
        # tag, so empty is unambiguously a failure.
        out = Native.aes_gcm_encrypt(@name, @key, @iv, @auth_data, data)
        raise ::OpenSSL::Cipher::CipherError, reason("AES-GCM encrypt failed") if out.empty?
        # ciphertext || tag: the C returns both in one value, and the tag is
        # always the last 16 bytes.
        @auth_tag = out.byteslice(out.bytesize - 16, 16)
        out.byteslice(@emitted, out.bytesize - 16 - @emitted)
      else
        if @expected_tag.empty?
          raise AuthTagError, "AEAD authentication tag verification failed: tag not set"
        end
        out = Native.aes_gcm_decrypt(@name, @key, @iv, @auth_data, data, @expected_tag)
        # The verdict is the answer's own first byte, not a second call: an
        # empty string is a legitimate plaintext, so it cannot also mean
        # "forged", and an out-of-band verdict can be read after another
        # thread has overwritten it. last_error is only the wording.
        raise ::OpenSSL::Cipher::CipherError, reason("AES-GCM decrypt failed") if out.empty?
        raise AuthTagError, "AEAD authentication tag verification failed: bad decrypt" if out.getbyte(0) == 0
        out.byteslice(1 + @emitted, out.bytesize - 1 - @emitted)
      end
    end

    # Available after #final on the encrypt side, as in CRuby.
    # tag_len, when given, is the length of the tag that is read: 1 to 16.
    def auth_tag(tag_len = nil)
      # CRuby's order: the length's conversion, the cipher, its sign, the tag
      n = nil.equal?(tag_len) ? nil : integer_arg(tag_len)
      raise ::OpenSSL::Cipher::CipherError, "authentication tag not supported by this cipher" unless @aead
      raise ArgumentError, "negative string size (or size too big)" if n && n < 0
      # only an encrypting cipher that has finished holds a tag to read
      unless @encrypting && @done
        raise ::OpenSSL::Cipher::CipherError, "retrieving the authentication tag failed: tag not set"
      end
      tag = [@auth_tag].join
      return tag unless n
      raise ::OpenSSL::Cipher::CipherError, "retrieving the authentication tag failed: invalid tag" if n == 0 || n > tag.bytesize
      tag.byteslice(0, n)
    end

    # CRuby's NUM2INT
    private def integer_arg(value)
      n = Native.int_arg(value)
      return n unless nil.equal?(n)
      case value
      when true, false then raise TypeError, "no implicit conversion of #{value} into Integer"
      end
      raise TypeError, "no implicit conversion of #{value.class} into Integer" unless value.respond_to?(:to_int, true)
      converted = value.__send__(:to_int)
      unless ::Integer === converted
        raise TypeError, "can't convert #{value.class} to Integer (#{value.class}#to_int gives #{converted.class})"
      end
      Native.int_arg(converted)
    end

    private

    # One native call per update: the IV the message started from (zeros
    # until one is set, as in CRuby) and how far into it the updates are.
    def ctr_update(data)
      raise ::OpenSSL::Cipher::CipherError, "key not set" unless @key_set
      data = OpenSSL.send(:comparison_string, data)
      return String.new(encoding: Encoding::BINARY) if data.empty?
      iv = @iv.empty? ? "\0" * 16 : @iv
      out = Native.aes_ctr(@name, @key, iv, @emitted, data)
      raise ::OpenSSL::Cipher::CipherError, reason("AES-CTR update failed") unless out.bytesize == data.bytesize
      @emitted += data.bytesize
      out
    end

    def cbc_reset
      @cbc_buf = String.new(encoding: Encoding::BINARY)
      @cbc_iv = ""
      @done = false
    end

    def cbc_update(data)
      raise ::OpenSSL::Cipher::CipherError, "key not set" unless @key_set
      raise ::OpenSSL::Cipher::CipherError, "cipher already finished" if @done
      data = OpenSSL.send(:comparison_string, data)
      return String.new(encoding: Encoding::BINARY) if data.empty?
      @cbc_iv = @iv.empty? ? "\0" * 16 : @iv if @cbc_iv.empty?
      @cbc_buf = @cbc_buf + data
      full = if @encrypting || @padding == 0
        (@cbc_buf.bytesize / 16) * 16
      else
        @cbc_buf.bytesize > 16 ? ((@cbc_buf.bytesize - 1) / 16) * 16 : 0
      end
      return String.new(encoding: Encoding::BINARY) if full == 0
      chunk = @cbc_buf.byteslice(0, full)
      @cbc_buf = @cbc_buf.byteslice(full, @cbc_buf.bytesize - full)
      res = Native.aes_cbc(@name, @key, @cbc_iv, chunk, @encrypting ? 1 : 0, 0)
      raise ::OpenSSL::Cipher::CipherError, reason("AES-CBC update failed") if res.empty?
      out = res.byteslice(1, res.bytesize - 1)
      @cbc_iv = @encrypting ? out.byteslice(out.bytesize - 16, 16) : chunk.byteslice(chunk.bytesize - 16, 16)
      out
    end

    def cbc_final
      raise ::OpenSSL::Cipher::CipherError, "key not set" unless @key_set
      raise ::OpenSSL::Cipher::CipherError, "cipher already finished" if @done
      @cbc_iv = @iv.empty? ? "\0" * 16 : @iv if @cbc_iv.empty?
      buf = @cbc_buf
      res = Native.aes_cbc(@name, @key, @cbc_iv, buf, @encrypting ? 1 : 0, @padding)
      raise ::OpenSSL::Cipher::CipherError, reason(@encrypting ? "AES-CBC encrypt failed" : "bad decrypt") if res.empty?
      @done = true
      @cbc_buf = String.new(encoding: Encoding::BINARY)
      res.byteslice(1, res.bytesize - 1)
    end

    # last_error is per-thread, so this is the caller's own reason; it is the
    # wording of a failure the return value has already established, never the
    # test for whether one happened.
    def reason(fallback)
      err = Native.last_error
      err.empty? ? fallback : err
    end
  end

  # Preserve the package's older spelling as an alias.
  CipherError = ::OpenSSL::Cipher::CipherError
end
