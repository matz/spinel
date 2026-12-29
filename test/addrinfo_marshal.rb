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
# (a resolver's message is the platform's)
def t; p yield; rescue Socket::ResolutionError => e; puts e.class; rescue SocketError, TypeError, ArgumentError, NameError => e; puts "#{e.class}: #{e.message}"; end
t { Addrinfo.new(Socket.sockaddr_in(80, "127.0.0.1"), nil, nil, 99).protocol }
# (macOS's resolver knows no protocol 99, so there new raises, not marshal_dump: a SocketError on both)
begin; Addrinfo.new(["AF_INET", 80, "h", "127.0.0.1"], nil, :RAW, 99).marshal_dump; rescue SocketError; puts "SocketError"; end
t { Addrinfo.new(Socket.sockaddr_un("/no/s"), :UNIX, 77).marshal_dump }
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
# a canonical name and an inspected name are nil or a String
["i\x11\"\x06n", "\"\x06ci\x11", "\"\x06c\"\x06n"].each do |names|
  t { Marshal.load("\x04\bU:\rAddrinfo[\f\"\fAF_INET[\a\"\x0E127.0.0.1\"\a80\"\fPF_INET\"\x10SOCK_STREAM\"\x10IPPROTO_TCP" + names).canonname }
end
# many in one dump: each payload is its own object
many = Array.new(3000) { |i| Addrinfo.tcp("10.0.#{i / 250}.#{i % 250}", 1000 + i) }
back = Marshal.load(Marshal.dump(many))
p back.size, back.each_with_index.all? { |a, i| a.ip_address == "10.0.#{i / 250}.#{i % 250}" && a.ip_port == 1000 + i }
# Socket::Constants has the same constants, and a NUL is in no name
["Constants::AF_INET", "Constants::SOCK_NONE"].each { |n| t { Socket.const_get(n) == Socket::AF_INET } }
["AF_INET\0BAD"].each { |n| begin; p Socket.const_get(n); rescue NameError => e; p e.message.b; end }
# each field of the Array is checked as CRuby's marshal_load does, and a NUL is in no name, address or port
def fields(i, v)
  a = ["AF_INET", ["127.0.0.1", "80"], "PF_INET", "SOCK_STREAM", "IPPROTO_TCP", nil, nil]
  a[i] = v
  "\x04\bU:\rAddrinfo" + Marshal.dump(a)[2..]
end
[[0, "AF_INET\0B"], [2, "PF_INET\0B"], [3, "SOCK_STREAM\0B"], [4, "IPPROTO_TCP\0B"], [1, ["127.0.0.1", "80\0B"]], [1, ["127.0.0.1\0x", "80"]],
 [0, 2], [2, 0], [3, 1], [4, 6], [4, 0], [0, nil], [1, "x"], [1, ["127.0.0.1", 80]], [3, "AF_UNIX"], [0, :AF_INET], [1, ["127.0.0.1", "http"]]].each do |i, v|
  t { Marshal.load(fields(i, v)).inspect }
end
class PortName
  def to_str = "80\0B"
end
["80\0B", "80", PortName.new].each { |s| t { Addrinfo.tcp("127.0.0.1", s).ip_port }; t { Addrinfo.udp("127.0.0.1", s).ip_port } }
# the two names keep a NUL, and the host is read after the port's expression has run
["a\0b"].each do |n|
  a = Marshal.load(fields(5, n))
  p a.canonname.b, a.marshal_dump[5].b
  p Marshal.load(fields(6, n)).marshal_dump[6].b
end
host = +"2001"
p Addrinfo.tcp(host, (host << ":db8:1:2:3:4:5:6"; "80")).ip_address
host = +"2001"
p Addrinfo.udp(host, (host << ":db8:1:2:3:4:5:6"; 80)).ip_address
# the protocol is a name for an IP address, whatever the protocol family
a = Addrinfo.new(Socket.sockaddr_in(80, "127.0.0.1"), nil, Socket::SOCK_STREAM, Socket::IPPROTO_TCP)
p a.marshal_dump, Marshal.load(Marshal.dump(a)).protocol == Socket::IPPROTO_TCP
t { Marshal.load(fields(2, "PF_UNSPEC")).pfamily }
# (a port's to_str runs once the host has been read)
class GrowingPort
  def initialize(host) = @host = host
  def to_str
    @host << ":7:8:9:a:b:c:d:e:f" * 20
    "80"
  end
end
host = +"2001:db8::1"
p Addrinfo.tcp(host, GrowingPort.new(host)).ip_address, host.size
host = +"2001:db8::1"
p Addrinfo.udp(host, GrowingPort.new(host)).ip_address

# a Marshal.load proc's own path: an object with a to_str is its String
class AddrinfoPath; def to_str = "run/" + "s"; end
unix_dump = Marshal.dump(Addrinfo.unix("run/orig"))
[AddrinfoPath.new, nil, 5].each do |r|
  begin
    p Marshal.load(unix_dump, proc { |v| v == "run/orig" ? r : v }).unix_path
  rescue TypeError => e
    puts e.message
  end
end

# a port's text is kept where it is not the port's own digits (an empty one is left out: macOS's resolver refuses it)
["80", "080", "0", "00", nil, 80].each do |port|
  a = Addrinfo.tcp("127.0.0.1", port)
  p a.marshal_dump[6], a.inspect
end
