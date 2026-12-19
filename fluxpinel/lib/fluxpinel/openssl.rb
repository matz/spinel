# openssl.rb -- OpenSSL::KDF.pbkdf2_hmac with its loop in C.
#
# The C loop handles SHA1 and SHA256. Other digests and nonpositive counts
# or lengths go to the package, which calls libcrypto.
module OpenSSL
  module Native
    native_func :fx_pbkdf2_hmac, [:string, :string, :int, :int, :int], :string, "fx_pbkdf2_hmac"
  end

  module KDF
    class << self
      alias_method :package_pbkdf2_hmac, :pbkdf2_hmac
    end

    def self.pbkdf2_hmac(pass, salt:, iterations:, length:, hash:)
      pass = OpenSSL.send(:comparison_string, pass)
      salt = OpenSSL.send(:comparison_string, salt)
      algo = hash.is_a?(Digest) ? hash.name : OpenSSL.send(:comparison_string, hash)
      sha1 = case algo.upcase
             when "SHA256" then 0
             when "SHA1"   then 1
             else return package_pbkdf2_hmac(pass, salt: salt, iterations: iterations, length: length, hash: algo)
             end
      iterations = pbkdf2_int(iterations)
      length = pbkdf2_int(length)
      if iterations <= 0 || length <= 0
        return package_pbkdf2_hmac(pass, salt: salt, iterations: iterations, length: length, hash: algo)
      end
      Native.fx_pbkdf2_hmac(pass, salt, iterations, length, sha1).b
    end
  end
end
