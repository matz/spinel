require 'openssl'
h = OpenSSL::HMAC.new("key", "SHA256")
g = OpenSSL::HMAC.new("key", "SHA256")
p h == g
h << "a"
p h == g
g << "a"
p h == g
p h.inspect
