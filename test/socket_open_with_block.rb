# The socket classes' open with a block yields the new socket, closes it when
# the block ends any way, and answers the block's value.
require "socket"
require "tmpdir"

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]

kept = nil
r = TCPSocket.open("127.0.0.1", port) do |s|
  kept = s
  s.write "hello\n"
  p s.class, s.closed?
  42
end
p r, kept.closed?
peer = server.accept
p peer.gets, peer.gets
peer.close

# left by break, next and an error, and closed in the block
p(TCPSocket.open("127.0.0.1", port) { |s| kept = s; break :broke })
p kept.closed?
p(TCPSocket.open("127.0.0.1", port) { |s| kept = s; next :nexted })
p kept.closed?
begin
  TCPSocket.open("127.0.0.1", port) { |s| kept = s; raise ArgumentError, "from the block" }
rescue ArgumentError => e
  p e.message, kept.closed?
end
p(TCPSocket.open("127.0.0.1", port) { |s| s.close; :closed_twice })

def leave(port)
  TCPSocket.open("127.0.0.1", port) { |s| $left = s; return "returned" }
  "not reached"
end
p leave(port), $left.closed?

# a block argument, a nil one, a Symbol's, and a block handed on
def with(port, &blk) = TCPSocket.open("127.0.0.1", port, &blk)
p with(port) { |s| s.peeraddr[3] }
plain = with(port)
p plain.class, plain.closed?
plain.close
p TCPSocket.open("127.0.0.1", port, &:closed?)
p(TCPSocket.open(*["127.0.0.1", port]) { |s| s.class })

# in a method of a class, beside a write to an instance variable
class Client
  def initialize(port) = @port = port
  def stop
    TCPSocket.open("127.0.0.1", @port) do |s|
      @sent = s.write "CLOSE"
    end
    @sent
  end
end
p Client.new(port).stop

# one open inside another
p(TCPSocket.open("127.0.0.1", port) { |a| TCPSocket.open("127.0.0.1", port) { |b| [a.closed?, b.closed?, a.equal?(b)] } })
server.close

# a constructor that fails does not run the block
begin
  TCPSocket.open("127.0.0.1", port) { |s| p :not_reached }
rescue SystemCallError => e
  p e.class
end

# the other classes
p(TCPServer.open("127.0.0.1", 0) { |s| kept = s; [s.class, s.addr[3]] }, kept.closed?)
p(UDPSocket.open { |s| kept = s; s.class }, kept.closed?)
p(Socket.open(:INET, :STREAM) { |s| kept = s; s.class }, kept.closed?)
path = File.join(Dir.tmpdir, "spinel_socket_open_block_#{Process.pid}.sock")
UNIXServer.open(path) do |us|
  p us.class
  p(UNIXSocket.open(path) { |s| s.write("x"); s.class })
  c = us.accept
  p c.read
  c.close
end
File.delete(path)
