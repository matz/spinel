# A user module's `.listen(...)` or a multi-arg `.bind(...)` beside
# `local_address` is not an Addrinfo socket maker, so
# TCPServer#accept_nonblock stays typed as IO rather than widening to
# untyped (the Makefile's infer-test compiles this with --warn-widen).
require "socket"

module ServerHelper
  def self.listen(host, port)
    TCPServer.new(host, port)
  end
end

module OneArgHelper
  def self.listen(port)
    TCPServer.new("127.0.0.1", port)
  end
end

class Binder
  def bind(tag)
    tag
  end
end

def read_two(io)
  io.read(2)
end

server = ServerHelper.listen("127.0.0.1", 0)
port = server.local_address.ip_port
other = OneArgHelper.listen(0)
other.close
p Binder.new.bind("ok")

client = TCPSocket.new("127.0.0.1", port)
client.write("hi")
server.wait_readable
peer = server.accept_nonblock
p read_two(peer)
peer.close
client.close
server.close
