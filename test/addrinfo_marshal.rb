# Addrinfo#marshal_dump, Marshal of an Addrinfo, and Socket.const_get, whose names the run time knows
require "socket"
[Addrinfo.tcp("127.0.0.1", 80), Addrinfo.udp("::1", 53), Addrinfo.ip("127.0.0.1"), Addrinfo.unix("foo"),
 Addrinfo.unix("foo", :DGRAM), Addrinfo.new(["AF_INET", 80, "host", "127.0.0.1"], nil, :STREAM, Socket::IPPROTO_TCP),
 Addrinfo.new(Socket.sockaddr_in(80, "127.0.0.1"))].each do |a|
  d = a.marshal_dump
  b = Marshal.load(Marshal.dump(a))
  p d, b, b.marshal_dump == d, b.to_sockaddr == a.to_sockaddr
end
x = Addrinfo.unix("s")
p Marshal.load(Marshal.dump([x, x, "after"])).then { |l| [l[0].equal?(l[1]), l[2]] }
def t; p yield; rescue SocketError, TypeError, NameError => e; puts "#{e.class}: #{e.message}"; end
t { Addrinfo.new(Socket.sockaddr_in(80, "127.0.0.1"), nil, nil, 99).protocol }
t { Addrinfo.new(["AF_INET", 80, "h", "127.0.0.1"], nil, :RAW, 99).marshal_dump }
t { Addrinfo.new(Socket.sockaddr_un("/tmp/s"), :UNIX, 77).marshal_dump }
t { Marshal.load("\x04\bU:\rAddrinfo[\f\"\fAF_NOPE[\a\"\x061\"\x062\"\fPF_INETi\0i\x0000") }
# a port by its service's name, digits or nil
t { Addrinfo.tcp("127.0.0.1", "http") }
t { Addrinfo.tcp("127.0.0.1", "80") }
t { Addrinfo.udp("127.0.0.1", nil).ip_port }
t { Addrinfo.tcp("127.0.0.1", :http) }
[81, "http"].each { |v| t { Addrinfo.tcp("127.0.0.1", v).ip_port } }
# constants by name
p Socket.const_get(:SOCK_STREAM) == Socket::SOCK_STREAM, Socket.const_get("AF_INET") == Socket::AF_INET
%w[SOCK_DGRAM IPPROTO_UDP].each { |n| p Socket.const_get(n) == (n == "SOCK_DGRAM" ? Socket::SOCK_DGRAM : 17) }
%i[SOL_SOCKET].each { |n| p Socket.const_get(n, false) == Socket::SOL_SOCKET }
t { Socket.const_get(:SOCK_NONE) }
%w[SOCK_NONE].each { |n| t { Socket.const_get(n) } }
