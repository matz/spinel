require "openssl"
class MyH < OpenSSL::HMAC
  def hexdigest = "custom"
end
h = OpenSSL::HMAC.new("k", "SHA256").update("a")
m = MyH.new("k", "SHA256").update("a")
p m.to_s == h.to_s
