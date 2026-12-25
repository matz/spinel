# spinel: int64
# Socket#recvfrom_nonblock and UDPSocket#recvfrom_nonblock: the payload and
# its sender, or the would-block answer; flags, an output buffer, and the
# errors in CRuby's order.
require "socket"
require "tmpdir"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue IOError, SystemCallError, ArgumentError, TypeError, RangeError, NoMethodError, FrozenError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

server = UDPSocket.new
server.bind("127.0.0.1", 0)
client = UDPSocket.new
client.bind("127.0.0.1", 0)
client.connect("127.0.0.1", server.addr[1])
port = client.addr[1]
deliver = lambda do |message|
  client.send(message, 0)
  IO.select([server], nil, nil, 5)
end

# nothing there
buffer = +"0123456789é"
try("empty") { server.recvfrom_nonblock(5, 0, buffer) }
p buffer
p server.recvfrom_nonblock(5, exception: false)
p server.recvfrom_nonblock(5, 0, buffer, exception: false)
try("exception nil") { server.recvfrom_nonblock(5, exception: nil) }
quiet = false
p server.recvfrom_nonblock(5, exception: quiet)
opts = { exception: false }
p server.recvfrom_nonblock(5, **opts)
begin
  server.recvfrom_nonblock(5)
rescue IO::WaitReadable => e
  p e.class, e.is_a?(Errno::EAGAIN)
end

# a datagram
deliver.("hello")
data, from = server.recvfrom_nonblock(30)
p data, data.encoding, from == ["AF_INET", port, "127.0.0.1", "127.0.0.1"]
deliver.("hello")
p server.recvfrom_nonblock(2, Socket::MSG_PEEK)[0]
p server.recvfrom_nonblock(3, 0)[0]
p server.recvfrom_nonblock(3, exception: false)
deliver.("")
p server.recvfrom_nonblock(3)[0]
deliver.("gone")
p server.recvfrom_nonblock(0)[0]

# the buffer is what the pair holds, and keeps its encoding
deliver.("hello")
pair = server.recvfrom_nonblock(3, 0, buffer)
p pair[0].equal?(buffer), buffer, buffer.encoding
deliver.("a\0b")
args = [10, 0, buffer]
server.recvfrom_nonblock(*args)
p buffer

# through a container
deliver.("boxed")
[server, 1].each { |s| p s.recvfrom_nonblock(9)[0] if s.is_a?(UDPSocket) }
p [server].first.recvfrom_nonblock(9, exception: false)

# the arguments
try("negative") { server.recvfrom_nonblock(-1) }
try("wide") { server.recvfrom_nonblock(1 << 40) }
try("nil flags") { server.recvfrom_nonblock(5, nil) }
try("buffer") { server.recvfrom_nonblock(5, 0, "abc".freeze) }
list = [1, 2, 3, 4]
try("count") { server.recvfrom_nonblock(*list) }
server.close
try("closed") { server.recvfrom_nonblock(5) }

# a Socket answers an Addrinfo
sock = Socket.new(:INET, :DGRAM)
sock.bind(Socket.sockaddr_in(0, "127.0.0.1"))
other = UDPSocket.new   # (macOS refuses a destination on a connected socket)
other.bind("127.0.0.1", 0)
other.send("addr", 0, "127.0.0.1", sock.local_address.ip_port)
IO.select([sock], nil, nil, 5)
data, from = sock.recvfrom_nonblock(10)
p data, from.is_a?(Addrinfo), data.is_a?(Addrinfo), from.class, from.ip_address, from.ip_port == other.addr[1], from.socktype == Socket::SOCK_DGRAM, from.protocol

# a stream: no sender, and nil at its end
a, b = Socket.pair(:UNIX, :STREAM)
try("stream") { a.recvfrom_nonblock(5) }
b.write("hi")
p a.recvfrom_nonblock(0)
p a.recvfrom_nonblock(5)
b.write("line\nrest")
a.gets
try("buffered") { a.recvfrom_nonblock(5) }
a.read(4)
b.close
keep = +"keep"
p a.recvfrom_nonblock(5, 0, keep), keep
p a.recvfrom_nonblock(5, exception: false)

# the classes that have it
unconnected = Socket.new(:INET, :STREAM)
begin
  unconnected.recvfrom_nonblock(5, exception: false)
rescue Errno::ENOTCONN => e
  p e.class
end
tcp = TCPServer.new("127.0.0.1", 0)
try("tcp") { tcp.recvfrom_nonblock(5) }
p [sock, client, tcp].map { |s| s.respond_to?(:recvfrom_nonblock) }

# the flags and the length are read as C ints before the buffer is converted
class Buffer
  def to_str
    puts "converted"
    +""
  end
end
begin
  sock.recvfrom_nonblock(1, 1 << 40, Buffer.new)
rescue RangeError => e
  puts e.message
end

# a sender bound to an abstract name keeps its bytes
if RUBY_PLATFORM.include?("linux")
  Dir.mktmpdir do |dir|
    here = Socket.sockaddr_un(dir + "/s")
    name = "\0spinel-#{Process.pid}"
    taker = Socket.new(:UNIX, :DGRAM)
    taker.bind(here)
    giver = Socket.new(:UNIX, :DGRAM)
    giver.bind(Socket.sockaddr_un(name))
    giver.send("one", 0, here)
    giver.send("two", 0, here)
    p taker.recvfrom_nonblock(5)[1].unix_path == name
    p taker.recvfrom(5)[1].unix_path == name
  end
else   # (no abstract names there)
  puts true, true
end

# `&.` on nil answers nil
[nil, 1, Addrinfo.tcp("127.0.0.1", 1)].each { |v| p v&.is_a?(Addrinfo) }
[nil, 1, Socket::Option.int(:INET, :SOCKET, :KEEPALIVE, 1)].each { |v| p v&.is_a?(Socket::Option) }
