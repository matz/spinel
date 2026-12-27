# sysaccept and accept of a Socket that only an Addrinfo made: the program calls nothing on Socket itself
require "socket"
server = Addrinfo.tcp("127.0.0.1", 0).listen
client = TCPSocket.new("127.0.0.1", server.local_address.ip_port)
fd, peer = server.sysaccept
p fd.is_a?(Integer), peer.class, peer.ip_port == client.local_address.ip_port
IO.for_fd(fd).close
second = TCPSocket.new("127.0.0.1", server.local_address.ip_port)
conn, from = server.accept
second.write("hi")
p conn.recv(2), from.ip_address
[conn, client, second, server].each { |s| s.close }
