# The openssl package's SSLServer#listen hands on to the server it was made
# with. A program that does not name SSLServer cannot make one, so the call
# is no Addrinfo socket maker, and TCPServer#accept_nonblock stays typed as
# IO (the Makefile's infer-test compiles this with --warn-widen).
require "socket"
require "openssl"

module ServerHelper
  def self.listen(port)
    TCPServer.new("127.0.0.1", port)
  end
end

def read_two(io)
  io.read(2)
end

server = ServerHelper.listen(0)
client = TCPSocket.new("127.0.0.1", server.local_address.ip_port)
client.write("hi")
server.wait_readable
peer = server.accept_nonblock
p read_two(peer)
peer.close
client.close
server.close
