require "socket"

# TCPSocket#recvfrom returns [payload, nil], then nil at EOF
server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.local_address.ip_port)
peer = server.accept
client.write("ok")
client.close
packet = peer.recvfrom(2)
p [packet.first, packet.last.nil?, peer.recvfrom(2).nil?]
peer.close
server.close

# UNIXSocket#recvfrom returns [payload, ["AF_UNIX", ""]], then nil at EOF
u1, u2 = UNIXSocket.pair
u1.write("hi")
u1.close
upkt = u2.recvfrom(2)
p [upkt, u2.recvfrom(2).nil?]
u2.close

# UDPSocket#recvfrom keeps sender address and returns "" for empty datagrams
s1 = UDPSocket.new
s1.bind("127.0.0.1", 0)
s2 = UDPSocket.new
s2.send("yo", 0, "127.0.0.1", s1.addr[1])
dpkt = s1.recvfrom(2)
p [dpkt[0], dpkt[1][0], dpkt[1][2], dpkt[1][1] > 0]
s2.send("", 0, "127.0.0.1", s1.addr[1])
epkt = s1.recvfrom(2)
p [epkt[0], epkt[1][0], epkt[1][2], epkt[1][1] > 0]
s1.close
s2.close
