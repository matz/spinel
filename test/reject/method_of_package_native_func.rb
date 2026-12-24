# A Method object of a package's native_func has no compiled function to
# bind, as a builtin module's has none. Its module is a user module, so it
# took the user method path and bound the Method to Object: the call answered
# nil, or raised NoMethodError for the function on an Object (#7554). It is
# refused at the call, naming it. The module defines the function itself for
# another Ruby, so the program has an answer there.
module Hasher
  if RUBY_ENGINE == "spinel"
    native_lib "digest"
    native_func :hexdigest, [:string], :cstring, "sp_crypto_sha256_hex"
  else
    require "digest"
    def self.hexdigest(data) = Digest::SHA256.hexdigest(data)
  end
end
h = { "a" => "x" }
p h.transform_values(&Hasher.method(:hexdigest))
