# A scheme's class of the program gives its port as DEFAULT_PORT, and + keeps the typecode of an FTP URI
require "uri"
class Foo < URI::Generic
  DEFAULT_PORT = 99
end
class Bar < URI::HTTP
  DEFAULT_PORT = 8080
end
class Baz < URI::HTTP
end
URI.register_scheme("FOO", Foo)
URI.register_scheme("BAR", Bar)
p Foo.default_port, Bar.default_port, Baz.default_port, URI::Generic.default_port, URI::File.default_port
u = URI("foo://h/p")
p u.port, u.default_port, u.to_s, URI("foo://h:99/p").to_s, URI("foo://h:98/p").to_s
b = URI("bar://h/p")
p b.port, b.to_s, URI("bar://h:80/p").to_s
p URI::HTTP.default_port, URI::HTTPS.default_port, URI::FTP.default_port, URI::WS.default_port, URI::WSS.default_port
p URI::LDAP.default_port, URI::LDAPS.default_port, URI::MailTo.default_port
f = URI("ftp://f.g/h;type=a")
["z", "/z", "../z", "z;type=i", "ftp://x/y", "ftp://x/y;type=i", "http://x/y"].each { |r| puts (f + r).to_s }
puts (f + URI("ftp://x/y;type=d")).to_s, f.merge(URI("ftp://x/y;type=d")).to_s, f.to_s
puts (URI("http://a/b/c?q#f") + "../d").to_s, URI("http://a/b/c").merge("e").to_s
begin
  URI("b") + "c"
rescue URI::BadURIError => e
  puts e.message
end
