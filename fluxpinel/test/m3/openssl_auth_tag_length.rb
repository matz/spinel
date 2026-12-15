# OpenSSL::Cipher#auth_tag with a length
require "openssl"

c = OpenSSL::Cipher.new("aes-256-gcm")
c.encrypt
c.key = "k" * 32
c.iv = "i" * 12
c.update("hello")
c.final
t = c.auth_tag
[12, 1, 16, nil, 2.5].each do |l|
  r = c.auth_tag(l)
  p [l, r.bytesize, r == t.byteslice(0, r.bytesize)]
end
[0, 17, -1, "x"].each do |l|
  c.auth_tag(l)
rescue => e
  p [l, e.class, e.message]
end

# a short tag round trip: GCM takes 1 to 16 bytes of tag on the decrypt side
def seal
  c = OpenSSL::Cipher.new("aes-256-gcm")
  c.encrypt
  c.key = "k" * 32
  c.iv = "i" * 12
  c.auth_data = "aad"
  ct = c.update("hello world") + c.final
  [ct, c.auth_tag]
end

def open_with(ct, tag, data = "aad")
  d = OpenSSL::Cipher.new("aes-256-gcm")
  d.decrypt
  d.key = "k" * 32
  d.iv = "i" * 12
  d.auth_tag = tag
  d.auth_data = data
  d.update(ct) + d.final
end

ct, tag = seal
[16, 15, 12, 8, 4, 1].each do |n|
  p [n, open_with(ct, tag.byteslice(0, n))]
  p [n, open_with(ct, ct.byteslice(0, 1) + tag.byteslice(1, n - 1)) ] rescue p [n, $!.class]
end
c12 = seal.then { |ct2, t2| t2.byteslice(0, 12) }
p open_with(ct, c12)
begin
  open_with(ct, c12, "other")
rescue OpenSSL::Cipher::CipherError => e
  p e.class
end
[0, 17].each do |n|
  open_with(ct, "t" * n)
rescue OpenSSL::Cipher::CipherError => e
  p [n, e.message]
end
begin
  open_with(ct, 5)
rescue TypeError => e
  p e.message
end
