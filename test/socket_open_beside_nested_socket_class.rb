# A class named like a socket class under another (`Cable::Socket`) is no reopening of the builtin: beside a
# program's own `def self.open`, `TCPSocket.open` still connects rather than reaching the private Kernel#open.
require "socket"

module Cable
  class Socket
  end
end

class Box
  def self.open(name)
    "box " + name
  end
end

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.open("127.0.0.1", server.addr[1])
peer = server.accept
client.write("hi\n")
puts peer.gets
puts Box.open("a")
client.close
peer.close
server.close
