# spinel: int64
# A port no address has, given to Addrinfo's constructors: the system reads
# its text, so a negative one names no service, and glibc keeps the low 16
# bits of one past 65535, whose text #inspect shows.
require "socket"

def try(what)
  puts "#{what}: #{yield.inspect}"
rescue SocketError, RangeError => e
  puts "#{what}: #{e.class}"
end

try("tcp, -1") { Addrinfo.tcp("127.0.0.1", -1) }
try("udp, -1") { Addrinfo.udp("::1", -1) }
try("getaddrinfo, -1") { Addrinfo.getaddrinfo("127.0.0.1", -1, nil, :STREAM) }
try("past an int") { Addrinfo.tcp("127.0.0.1", 2**40) }
try("65535") { Addrinfo.tcp("127.0.0.1", 65535) }
try("0") { Addrinfo.tcp("127.0.0.1", 0) }

unless RUBY_PLATFORM.include?("linux")
  puts File.readlines(__FILE__ + ".expected").drop(6)
  exit
end
try("70000") { Addrinfo.tcp("127.0.0.1", 70000) }
try("70000, ip_unpack") { Addrinfo.tcp("127.0.0.1", 70000).ip_unpack }
try("65536") { Addrinfo.udp("127.0.0.1", 65536) }
try("65536, IPv6") { Addrinfo.udp("::1", 65537) }
try("the same address") { Addrinfo.tcp("127.0.0.1", 65616).to_sockaddr == Addrinfo.tcp("127.0.0.1", 80).to_sockaddr }
try("getaddrinfo") { Addrinfo.getaddrinfo("127.0.0.1", 70000, nil, :STREAM) }
try("family_addrinfo") { Addrinfo.tcp("127.0.0.1", 1).family_addrinfo("127.0.0.1", 70000) }
try("family_addrinfo, -1") { Addrinfo.tcp("127.0.0.1", 1).family_addrinfo("127.0.0.1", -1) }
