# recv and recvfrom take recvfrom(2)'s flags after the length: 0 reads as
# the one-argument form does, and Socket::MSG_PEEK leaves the bytes queued.
require "socket"

rx = UDPSocket.new
rx.bind("127.0.0.1", 0)
port = rx.local_address.ip_port
tx = UDPSocket.new

tx.send("hi", 0, "127.0.0.1", port)
p rx.recvfrom(2, 0).first

tx.send("peek", 0, "127.0.0.1", port)
mesg, from = rx.recvfrom(10, Socket::MSG_PEEK)
p [mesg, from[0], from[3]]
p rx.recv(10, 0)

tx.send("again", 0, "127.0.0.1", port)
p rx.recv(3, Socket::MSG_PEEK)
p rx.recvfrom(10, 0).first

# a socket a block takes as its parameter is a boxed handle
tx.send("boxed", 0, "127.0.0.1", port)
[rx].each { |s| p s.recvfrom(10, 0).first }

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
conn = server.accept
client.write("stream")
p conn.recv(3, Socket::MSG_PEEK)
p conn.recv(6, 0)
[client, conn, server, rx, tx].each(&:close)
