# The algorithm argument of Digest.new, the class-method forms and HMAC is a
# Digest object, which gives its algorithm and nothing it was fed, or a String
# (or what converts to one with to_str); anything else raises TypeError.
require "openssl"

D = OpenSSL::Digest
H = OpenSSL::HMAC

def show(label)
  puts "#{label}: #{yield}"
rescue TypeError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
rescue D::DigestError => e
  # the rest of the message is libcrypto's, and varies with its version
  puts "#{label}: #{e.class} #{e.message[/unsupported digest algorithm: \w+/]}"
end

# A subclass's own #name does not change its algorithm.
class Renamed < OpenSSL::Digest::SHA1
  def name = "SHA256"
end

class ToStr
  def to_str = "sha256"
end

class ToS
  def to_s = "sha256"
end

fed = D::SHA1.new("fed")
show("object") { D.new(fed).hexdigest }
show("object and data") { D.new(fed, "abc").hexdigest }
show("object unchanged") { fed.hexdigest }
show("class") { D.new(fed).class }
["MD5", "SHA1", "SHA256", "SHA384", "SHA512"].each do |name|
  show(name) { D.new(D.new(name, "x")).name }
end
show("renamed") { D.new(Renamed.new).name }
show("to_str") { D.new(ToStr.new).name }

show("symbol") { D.new(:SHA1).name }
show("digest class") { D.new(D::SHA1).name }
show("nil") { D.new(nil).name }
show("integer") { D.new(1).name }
show("to_s") { D.new(ToS.new).name }
show("null byte") { D.new("SHA1\0").name }
show("unknown") { D.new("wd40").name }
# the algorithm is read before the data
show("both bad") { D.new(:SHA1, 5).name }
show("unknown, bad data") { D.new("wd40", 5).name }

show("one-shot object") { D.hexdigest(fed, "abc") }
show("one-shot symbol") { D.hexdigest(:SHA1, "abc") }

show("hmac object") { H.hexdigest(fed, "k", "abc") }
show("hmac renamed") { H.hexdigest(Renamed.new, "k", "abc") }
show("hmac to_str") { H.hexdigest(ToStr.new, "k", "abc") }
show("hmac symbol") { H.hexdigest(:SHA1, "k", "abc") }
show("hmac nil") { H.hexdigest(nil, "k", "abc") }
show("hmac new object") { H.new("k", fed).hexdigest }
show("hmac new symbol") { H.new("k", :SHA1).hexdigest }
