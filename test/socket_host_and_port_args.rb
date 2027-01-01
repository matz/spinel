# spinel: int64
# The host and port of a socket call, as getaddrinfo(3) is asked for them: a
# host is a String, nil, or an IPv4 address as an Integer, with "" and "<any>"
# for the wildcard address and "<broadcast>" for the broadcast one; a port is
# an Integer, a String of digits, a service's name, or nil.
require "socket"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue SocketError, SystemCallError, ArgumentError, TypeError, RangeError => e
  puts "#{label}: #{e.class}#{": #{e.message}" unless e.is_a?(SocketError)}"
end

LOOPBACK = ["127.0.0.1", "::1"]
server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]

puts "-- TCPServer.new"
["", "<any>", Socket::INADDR_ANY, Socket::INADDR_LOOPBACK, "127.0.0.1"].each do |host|
  try(host.inspect) { TCPServer.new(host, 0).addr[3] }
end
[nil, "", "0"].each do |q|
  try("port #{q.inspect}") { s = TCPServer.new("127.0.0.1", q); s.addr[1] > 0 }
end
try("one argument") { s = TCPServer.new("0"); s.addr[1] > 0 }

puts "-- TCPSocket.new"
["", "<any>", Socket::INADDR_LOOPBACK].each do |host|
  try(host.inspect) { TCPSocket.new(host, port).peeraddr[3] }
end
try("port as a String") { TCPSocket.new("127.0.0.1", port.to_s).peeraddr[1] == port }
try("with a timeout") { TCPSocket.new(Socket::INADDR_LOOPBACK, port.to_s, connect_timeout: 5).peeraddr[3] }
try("Socket.tcp") { Socket.tcp("127.0.0.1", port.to_s).remote_address.ip_port == port }

puts "-- UDPSocket"
["", "<any>", Socket::INADDR_ANY, Socket::INADDR_LOOPBACK, nil].each do |host|
  try("bind #{host.inspect}") { u = UDPSocket.new; u.bind(host, 0); u.addr[3] }
end
["0", nil, ""].each do |q|
  try("bind to port #{q.inspect}") { u = UDPSocket.new; u.bind("127.0.0.1", q); u.addr[1] > 0 }
end
try("connect to nil") { u = UDPSocket.new; u.connect(nil, 9); u.peeraddr.values_at(1, 3) }
try("connect to a String port") { u = UDPSocket.new; u.connect("127.0.0.1", "9"); u.peeraddr[1] }
try("connect to <broadcast>") do
  u = UDPSocket.new
  u.setsockopt(:SOCKET, :BROADCAST, true)
  u.connect("<broadcast>", 9)
  u.peeraddr[3]
end
receiver = UDPSocket.new
receiver.bind("127.0.0.1", 0)
to = receiver.addr[1]
sender = UDPSocket.new
[["127.0.0.1", to.to_s], [Socket::INADDR_LOOPBACK, to], ["", to], [nil, to]].each do |host, q|
  try("send to #{host.inspect}") { sender.send("x", 0, host, q); receiver.recvfrom(1)[0] }
end
begin
  sender.send("x", 0, "<broadcast>", to)
rescue Errno::EACCES => e
  puts e.message.sub(to.to_s, "PORT")
end

puts "-- Socket.sockaddr_in"
[["", 1], ["<any>", "2"], ["<broadcast>", 3], [0x01020304, 4], ["127.0.0.1", nil], ["0:0:0::1", ""]].each do |host, q|
  try("#{host.inspect}, #{q.inspect}") { Socket.unpack_sockaddr_in(Socket.sockaddr_in(q, host)) }
end
try("nil") { LOOPBACK.include?(Socket.unpack_sockaddr_in(Socket.sockaddr_in(5, nil))[1]) }

puts "-- IPSocket.getaddress"
["", "<any>", "<broadcast>", 0xffffffff, -1, "1:0::2", nil].each { |host| try(host.inspect) { IPSocket.getaddress(host) } }

puts "-- Addrinfo"
["", "<any>", "<broadcast>", 0x7f000001, "::1", "0:0:0:0:0:0:0:1", "2001:0DB8::0001"].each do |host|
  try(host.inspect) { [Addrinfo.tcp(host, 80), Addrinfo.udp(host, "80"), Addrinfo.ip(host)] }
  try("list") { Addrinfo.getaddrinfo(host, 80, nil, :STREAM) }
end
a = Addrinfo.tcp("2001:0DB8:0:0::1", 80)
p a.ip_address, a.inspect_sockaddr, Socket.unpack_sockaddr_in(a.to_sockaddr)
try("nil") { a = Addrinfo.tcp(nil, 80); [LOOPBACK.include?(a.ip_address), a.ip_port] }
try("ip of nil") { Addrinfo.ip(nil) }

puts "-- neither"
[1.5, :sym, "a\0b", 2**32, -2**31 - 1].each do |host|
  try("host #{host.inspect}") { Addrinfo.tcp(host, 80) }
  try("host #{host.inspect}") { TCPSocket.new(host, port) }
end
[1.5, :sym, "a\0b", "no such service", -1].each do |q|
  try("port #{q.inspect}") { UDPSocket.new.bind("127.0.0.1", q) }
  try("port #{q.inspect}") { Socket.sockaddr_in(q, "127.0.0.1") }
end

# each argument is evaluated once, in order, and an object converts with to_str
class Name
  def to_str = "127.0.0.1"
end
def say(value)
  puts "evaluated #{value.class}"
  value
end
p TCPSocket.new(say(Name.new), say(port)).peeraddr[3]
