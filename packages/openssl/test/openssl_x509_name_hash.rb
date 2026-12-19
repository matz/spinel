# X509::Name#hash is X509_NAME_hash, so format("%08x.0", name.hash) is the
# c_rehash file name; hash_old is X509_NAME_hash_old; eql? and hash let a
# Name be a Hash key.
require "openssl"

n = OpenSSL::X509::Name.parse("/C=US/O=Ex/CN=a b")
same = OpenSSL::X509::Name.parse("/C=US/O=Ex/CN=a b")
other = OpenSSL::X509::Name.parse("/C=KR/CN=Mapo")
empty = OpenSSL::X509::Name.new

p n.hash
p n.hash_old
puts format("%08x.0", n.hash)
puts format("%08x.0", other.hash)
p other.hash_old
p empty.hash
p empty.hash_old
p n.hash == same.hash
p n.hash == other.hash
p n.eql?(same)
p n.eql?(other)
p n.eql?("x")
p({ n => 1 }[same])
p({ n => 1 }[other])
