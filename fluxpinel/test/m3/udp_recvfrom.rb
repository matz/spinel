# UDPSocket#recvfrom answers the bytes and the sender, recv takes flags
require "socket"
server = UDPSocket.new
server.bind("127.0.0.1", 0)
client = UDPSocket.new
client.bind("127.0.0.1", 0)
client.send("one\0two", 0, "127.0.0.1", server.addr[1])
p server.recv(3, Socket::MSG_PEEK)
data, from = server.recvfrom(100)
p data, data.encoding, from.size, from[0], from[1] == client.addr[1], from[3]
waiting = Thread.new { server.recvfrom(100)[0] }
server.send("back", 0, from[3], from[1])
p client.recvfrom(2, 0)[0]
client.send("late", 0, "127.0.0.1", server.addr[1])
p waiting.value
client.send("again", 0, "127.0.0.1", server.addr[1])
p server.recvfrom(2, Socket::MSG_PEEK).first, server.recv(10)
client.close
server.close

reader, writer = UNIXSocket.pair
writer.close
p reader.recv(1), reader.recvfrom(1)
reader.close
