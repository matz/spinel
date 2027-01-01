# A class of a socket class's name inside a module is the program's own: its openers are its methods, and what is
# defined on it leaves the built-in's openers alone.
require "socket"

module Cable
  class TCPSocket
    def self.open(a) = yield(a)
  end
  class Socket; end
  class << Socket
    def tcp(*a) = [:cable, a.size]
  end
  def Socket.unix(path) = [:cable, path]
  class << ::UNIXSocket
    def open(*a) = [:mine, a.size]
  end
  def self.own = TCPSocket.open(1) { |x| [:cable, x] }
  def self.builtin(port) = ::TCPSocket.open("127.0.0.1", port) { |x| x.class }
  def self.tcp = Socket.tcp(1, 2)
  def self.unix = Socket.unix("a")
end
class Socket
  class << (self)
    def udp_server_sockets(*)
      yield :custom
    end
  end
end

p Cable.own, Cable.tcp, Cable.unix
p Cable::TCPSocket.open(2) { |x| x }
p UNIXSocket.open("a", 1) { 2 }
p Socket.udp_server_sockets("unused") { |v| v }

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
p Cable.builtin(port)
p TCPSocket.open("127.0.0.1", port) { |x| x.class }
p Socket.tcp("127.0.0.1", port) { |x| x.class }
server.close
