# spinel: int64
require "socket"

# TCPSocket.gethostbyname, Socket.gethostbyname and Socket.gethostbyaddr:
# [name, aliases, family, address...], the addresses as text for TCPSocket's
# and packed for the others. Only what every machine's resolver answers is
# printed. (CRuby warns that each is deprecated.)
$VERBOSE = nil

def try
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

puts "-- numeric hosts"
%w[127.0.0.1 ::1].each do |ip|
  text = TCPSocket.gethostbyname(ip)
  bytes = Socket.gethostbyname(ip)
  family = ip == "::1" ? Socket::AF_INET6 : Socket::AF_INET
  p text[0], text[1], text[2] == family, text[3..]
  p bytes[0], bytes[1], bytes[2] == family, bytes[3..]
  p text[0].encoding, text[3].encoding, bytes[3].encoding, bytes[3].frozen?
end
try { TCPSocket.gethostbyname("<any>").values_at(0, 3) }
try { TCPSocket.gethostbyname("<broadcast>").values_at(0, 3) }
try { TCPSocket.gethostbyname("").values_at(0, 3) }
try { TCPSocket.gethostbyname(0x7f000001).values_at(0, 3) }
try { Socket.gethostbyname("<broadcast>").values_at(0, 3) }

puts "-- localhost"
info = TCPSocket.gethostbyname("localhost")
p info[0].class, info[1].class, [Socket::AF_INET, Socket::AF_INET6].include?(info[2])
p info[1].all? { |a| a.is_a?(String) }
p info[3..].all? { |a| ["127.0.0.1", "::1"].include?(a) }
p info[3..] == Socket.gethostbyname("localhost")[3..].map { |b| b.bytesize == 4 ? "127.0.0.1" : "::1" }

puts "-- by address"
v4 = [127, 0, 0, 1].pack("C4")
v6 = ([0] * 15 + [1]).pack("C16")
[[v4], [v4, nil], [v4, Socket::AF_INET], [v4, :INET], [v4, "AF_INET"]].each do |a|
  host = a.size == 1 ? Socket.gethostbyaddr(a[0]) : Socket.gethostbyaddr(a[0], a[1])
  p host[0].class, host[0].empty?, host[1].class, host[2] == Socket::AF_INET, host[3] == v4, host[3].encoding
end
try { Socket.gethostbyaddr(v4, :INET6) }
try { Socket.gethostbyaddr(v6, :INET) }
try { Socket.gethostbyaddr("abc") }
try { Socket.gethostbyaddr("127.0.0.1") }
try { Socket.gethostbyaddr("") }

puts "-- arguments"
try { Socket.gethostbyaddr(v4, :FOO) }
try { Socket.gethostbyaddr(v4, []) }
try { Socket.gethostbyaddr(v4, 2**40) }
try { Socket.gethostbyaddr(nil) }
try { Socket.gethostbyaddr(1, :FOO) }
try { TCPSocket.gethostbyname(:localhost) }
try { TCPSocket.gethostbyname(1.5) }
try { TCPSocket.gethostbyname("a\0b") }
try { TCPSocket.gethostbyname("a" * 1100) }
begin
  TCPSocket.gethostbyname(nil)
rescue SocketError => e
  p e.class
end

puts "-- getaddrinfo's reverse_lookup"
name = Socket.gethostbyaddr(v4)[0]
[nil, false, :numeric].each do |flag|
  p Socket.getaddrinfo("127.0.0.1", 80, nil, :STREAM, nil, nil, flag).map { |r| r[1..3] }
end
[true, :hostname].each do |flag|
  p Socket.getaddrinfo("127.0.0.1", 80, nil, :STREAM, nil, nil, flag).all? { |r| r[2] == name && r[3] == "127.0.0.1" }
end
try { Socket.getaddrinfo("127.0.0.1", 80, nil, :STREAM, nil, nil, :other) }
