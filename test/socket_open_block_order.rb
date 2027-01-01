# The call that opens a socket, given a block argument that runs code: that runs after the arguments and before the
# socket is made, so one that raises leaves no connection. A method of an opener's name elsewhere in the program
# leaves the openers alone.
require "socket"
require "tmpdir"

class Other
  def self.tcp = :mine
end
class Socket
  class << Other
    def unix(x) = [:other, x]
  end
end
class << UNIXSocket
  def open(*a) = [:unix, a.size]
end
class UDPSocket
  def self.open(*a) = [:own, a.size]
end
class Array
  def listen = yield(size > 0)
end
class Conn
  def initialize(port) = @port = port
  def note(x) = (puts(x); x)
  def host = note("127.0.0.1")
  def stop = raise("stop")
  def made = (puts("block"); proc { |s| s.class })
  def tcp = Socket.tcp(host, @port, &made)
  def both = Addrinfo.tcp(host, @port).connect(timeout: note(3), &made)
  def splat(a) = TCPSocket.open(*a, &made)
  def handed(&b) = Socket.tcp("127.0.0.1", @port, &b)
end

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
c = Conn.new(port)
p (Socket.tcp("127.0.0.1", port, &c.stop) rescue $!.message)
p (Addrinfo.tcp("127.0.0.1", port).connect(&c.stop) rescue $!.message)
p (TCPSocket.open("127.0.0.1", port, &c.stop) rescue $!.message)
p server.wait_readable(0.1)
p c.tcp, c.both, c.splat(["127.0.0.1", port])
p c.handed { |s| s.class }
s = c.handed
p s.closed?
s.close

p Other.tcp, Other.unix(1), UDPSocket.open(1, 2), UNIXSocket.open("a", 1)
TCPSocket.open("127.0.0.1", port) { |x| p x.class }
path = File.join(Dir.tmpdir, "sp_open_order_#{$$}")
listener = UNIXServer.new(path)
p Socket.unix(path) { |x| x.class }
listener.close
File.unlink(path)
Addrinfo.getaddrinfo("127.0.0.1", 0).listen { |v| p v }

# a UDP server on a port the system picks has that port alone
servers = Socket.udp_server_sockets("127.0.0.1", 0)
p servers.map { |u| u.getsockopt(:SOCKET, :REUSEADDR).bool }
p (Addrinfo.udp("127.0.0.1", servers[0].local_address.ip_port).bind { 1 } rescue $!.class)
servers.each(&:close)
