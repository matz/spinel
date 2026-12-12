require "openssl"

# The one-shot HMAC forms convert their key and data as CRuby does. A nil in
# a slot that also holds Strings must raise, not sign as the empty String.
class KeyLike
  def to_str = "k"
end

def show(label)
  puts "#{label}: #{yield}"
rescue TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def hex(algo, key, data) = OpenSSL::HMAC.hexdigest(algo, key, data)
def raw(algo, key, data) = OpenSSL::HMAC.digest(algo, key, data).unpack1("H*")
def b64(algo, key, data) = OpenSSL::HMAC.base64digest(algo, key, data)

["SHA256", "SHA1", "SHA384", "SHA512"].each do |a|
  show("#{a} hex") { hex(a, "k", "x") }
  show("#{a} hex nil key") { hex(a, nil, "x") }
  show("#{a} hex nil data") { hex(a, "k", nil) }
  show("#{a} digest") { raw(a, "k", "x") }
  show("#{a} digest nil key") { raw(a, nil, "x") }
  show("#{a} digest nil data") { raw(a, "k", nil) }
  show("#{a} base64") { b64(a, "k", "x") }
  show("#{a} base64 nil key") { b64(a, nil, "x") }
  show("#{a} base64 nil data") { b64(a, "k", nil) }
end

show("literal nil key") { OpenSSL::HMAC.hexdigest("SHA256", nil, "x") }
show("literal nil data") { OpenSSL::HMAC.hexdigest("SHA256", "k", nil) }
show("to_str key") { OpenSSL::HMAC.hexdigest("SHA256", KeyLike.new, "x") }
