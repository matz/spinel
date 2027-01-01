# spinel: int64
# spinel: linux -- the socket types a service's name or a raw socket gives, and a port past 65535, are the C library's to answer
# getaddrinfo takes a service's name as it is: the name has a port only for
# the socket types it is listed for. The host converts ahead of the port.
require "socket"

rows = File.exist?("/etc/services") ? File.binread("/etc/services").lines.map { |l| l.sub(/#.*/, "").split } : []
def only(rows, proto, other)
  others = rows.select { |r| r[1].to_s.end_with?(other) }.flat_map { |r| [r[0]] + r.drop(2) }
  rows.select { |r| r[1].to_s.end_with?(proto) && !others.include?(r[0]) }.map { |r| r[0] }[0]
end
udp = only(rows, "/udp", "/tcp")
tcp = only(rows, "/tcp", "/udp")

def try(what)
  puts "#{what}: #{yield.inspect}"
rescue Socket::ResolutionError, RangeError, ArgumentError => e
  puts "#{what}: #{e.class}"
end
def types(name, type = nil)
  name ? Addrinfo.getaddrinfo("127.0.0.1", name, nil, type).map { |a| a.socktype } : []
end
def socket_types(name, type = nil)
  name ? Socket.getaddrinfo("127.0.0.1", name, nil, type).map { |r| r[5] } : []
end

try("a UDP service, any type") { !udp || !types(udp).include?(Socket::SOCK_STREAM) }
try("a TCP service, any type") { !tcp || !types(tcp).include?(Socket::SOCK_DGRAM) }
try("a UDP service of a stream") { types(udp || "no-such-service", :STREAM) }
try("a TCP service of a datagram") { types(tcp || "no-such-service", :DGRAM) }
try("Socket, a UDP service, any type") { !udp || !socket_types(udp).include?(Socket::SOCK_STREAM) }
try("Socket, a UDP service of a stream") { socket_types(udp || "no-such-service", :STREAM) }
try("Socket, an Integer host") { Socket.getaddrinfo(2130706433, udp || "no-such-service", nil, :STREAM).size }
try("no such service") { types("no-such-service") }
try("digits") { Addrinfo.getaddrinfo("127.0.0.1", "80", nil, :STREAM).map(&:ip_port) }
try("a raw socket") { Addrinfo.getaddrinfo("127.0.0.1", 80, nil, :RAW).map(&:ip_port) }
try("leading zeros") { %i[RAW STREAM].map { |ty| Addrinfo.getaddrinfo("127.0.0.1", "000080", nil, ty)[0].ip_port } }
try("past a port") { Addrinfo.getaddrinfo("127.0.0.1", "70000", nil, :RAW) }
try("a long name") { types("0" * 32) }
try("an empty String") { Addrinfo.getaddrinfo("127.0.0.1", "", nil, :STREAM).map(&:ip_port) }
try("nil") { Addrinfo.getaddrinfo("127.0.0.1", nil, nil, :STREAM).map(&:ip_port) }
try("a NUL") { types("8\0") }
try("past an int") { Socket.getaddrinfo("127.0.0.1", 2**40) }

# (CRuby takes a service of 31 bytes and no more, wherever one goes)
[31, 32].each do |n|
  zeros = "0" * n
  try("#{n} bytes, UDPSocket#bind") { UDPSocket.new.bind("127.0.0.1", zeros) }
  try("#{n} bytes, TCPServer.new") { TCPServer.new("127.0.0.1", zeros).close }
  try("#{n} bytes, pack_sockaddr_in") { Socket.pack_sockaddr_in(zeros, "127.0.0.1").bytesize }
end

class Said
  def initialize(name, value)
    @name = name
    @value = value
  end

  def to_str
    puts "#{@name} converts"
    @value
  end
end
def said = [Said.new("the host", "127.0.0.1"), Said.new("the port", "80")]
h, po = said
p Addrinfo.getaddrinfo(h, po, nil, :STREAM).size
h, po = said
p Socket.getaddrinfo(h, po, nil, :STREAM).size
begin
  TCPSocket.new("127.0.0.1", Said.new("a long port", "0" * 32))
rescue ArgumentError => e
  puts e.message
end
