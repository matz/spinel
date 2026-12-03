require "socket"

# a stream reports no sender: recvfrom pairs the bytes with nil, and
# answers nil itself once the peer has closed
server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.local_address.ip_port)
peer = server.accept
client.write("abcok")
p peer.recvfrom(2, Socket::MSG_PEEK)
p peer.recvfrom(0)
p peer.recvfrom(3)
client.close
packet = peer.recvfrom(2)
p [packet.first, packet.last.nil?, packet.first.encoding]
data, from = peer.recvfrom(10)
p [data, from]
p peer.recvfrom(2).nil?
[peer].each { |s| p s.recvfrom(4) }

# a UNIX stream names its sender's path, empty for an unbound one
a, b = UNIXSocket.pair
a.write("un")
p b.recvfrom(10)
a.close
p b.recvfrom(10)

# a datagram still names its sender, and an empty one is ""
u1 = UDPSocket.new
u1.bind("127.0.0.1", 0)
u2 = UDPSocket.new
u2.bind("127.0.0.1", 0)
u2.send("dg", 0, "127.0.0.1", u1.local_address.ip_port)
d = u1.recvfrom(10)
p [d[0], d[1][0], d[1][1] == u2.local_address.ip_port, d[1][2], d[1][3]]
u2.send("", 0, "127.0.0.1", u1.local_address.ip_port)
e = u1.recvfrom(10)
p [e[0], e[1][0], e[1][2]]

t = Thread.new(TCPServer.new("127.0.0.1", 0)) do |srv|
  c = TCPSocket.new("127.0.0.1", srv.local_address.ip_port)
  s = srv.accept
  c.write("thr")
  c.close
  [s.recvfrom(8), s.recvfrom(8)]
end
p t.value
