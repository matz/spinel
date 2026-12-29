# A socket reopened onto a file answers the file's path, also once closed.
require "socket"

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
udp = UDPSocket.new
p server.path, client.path, udp.path
[server, client, udp].each { |socket| socket.reopen("/dev/null") }
p server.path, client.path, udp.path, udp.to_path
left, right = UNIXSocket.pair
p left.path
left.reopen("/dev/null")
p left.path, right.path
[server, client, udp, left, right].each(&:close)
p server.path, udp.path
