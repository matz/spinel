# HMAC with MD5: the test cases 1, 2, 3 and 6 of RFC 2202, an empty key, and a NUL in the data
require "openssl"
[["\x0b" * 16, "Hi There"], ["Jefe", "what do ya want for nothing?"], ["\xaa".b * 16, "\xdd".b * 50], ["\xaa".b * 80, "Test Using Larger Than Block-Size Key - Hash Key First"], ["", ""], ["k", "a\0b"]].each do |key, data|
  puts OpenSSL::HMAC.hexdigest("MD5", key, data)
  puts OpenSSL::HMAC.hexdigest("md5", key, data)
  puts OpenSSL::HMAC.base64digest("MD5", key, data)
  p OpenSSL::HMAC.digest(OpenSSL::Digest.new("MD5"), key, data).bytesize
  h = OpenSSL::HMAC.new(key, "MD5")
  copy = h.dup
  data.each_char { |c| h << c }
  puts h.hexdigest, copy.hexdigest, h.reset.update(data).hexdigest
end
