# Forked workers share the listener's file status flags. Restoring blocking
# mode after one accept can strand another worker inside accept(2).
require "socket"
require "io/nonblock"

server = TCPServer.new("127.0.0.1", 0)
server.nonblock = false
p server.accept_nonblock(exception: false)
p server.nonblock?

server.nonblock = false
begin
  server.accept_nonblock
rescue IO::WaitReadable
  p server.nonblock?
end

client = TCPSocket.new("127.0.0.1", server.addr[1])
server.nonblock = false
peer = server.accept_nonblock
p server.nonblock?
peer.close
client.close
server.close
