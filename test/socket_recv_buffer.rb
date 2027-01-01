# The buffer argument of recv, recvfrom and recv_nonblock: the bytes go into
# the String given, which keeps its encoding and is what the call answers. A
# read that would block and a stream at its end leave it alone. The three take
# their arguments from a splat as well.
require "socket"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue ArgumentError, TypeError, FrozenError, IO::WaitReadable => e
  puts "#{label}: #{e.class}: #{e.message}"
end

a, b = UNIXSocket.pair(:DGRAM)
buf = +"before"
try("recv") { a.send("hello", 0); got = b.recv(10, 0, buf); [got, buf, got.equal?(buf), buf.encoding] }
try("less than it held") { a.send("hey", 0); b.recv(10, 0, buf); buf }
try("a long datagram") { a.send("hello world", 0); b.recv(5, 0, buf); buf }
try("a nil buffer") { a.send("nil", 0); b.recv(10, 0, nil) }
try("nil flags") { a.send("flags", 0); b.recv(10, nil, buf); buf }
try("a peek") { a.send("peeked", 0); [b.recv(4, Socket::MSG_PEEK, buf), b.recv(10, 0, +"")] }
binary = "".b
try("a binary buffer") { a.send("\u00e9", 0); b.recv(10, 0, binary); [binary, binary.encoding] }
try("a frozen buffer") { b.recv(10, 0, "literal".freeze) }
try("an Integer buffer") { b.recv(10, 0, 3) }
try("recvfrom") { a.send("pair", 0); b.recvfrom(10, 0, buf); buf }

receiver = UDPSocket.new
receiver.bind("127.0.0.1", 0)
sender = UDPSocket.new
sender.connect("127.0.0.1", receiver.addr[1])
try("UDP recvfrom") do
  sender.send("from", 0)
  got, from = receiver.recvfrom(10, 0, buf)
  [buf, got.equal?(buf), from[1] == sender.addr[1], from[3]]
end
try("would block") { receiver.recv_nonblock(10, 0, buf) }
try("without exception") { [receiver.recv_nonblock(10, 0, buf, exception: false), buf] }
try("recv_nonblock") do
  sender.send("nonblock", 0)
  receiver.wait_readable(5)
  got = receiver.recv_nonblock(10, 0, buf)
  [buf, got.equal?(buf)]
end
try("recv_nonblock's flags") do
  sender.send("twice", 0)
  receiver.wait_readable(5)
  [receiver.recv_nonblock(10, Socket::MSG_PEEK), receiver.recv_nonblock(10, 0)]
end

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
peer = server.accept
try("a stream") { client.write("stream"); peer.recv(3, 0, buf); buf }
try("the rest") { peer.recv(100, 0, buf); buf }
client.close
try("its end") { [peer.recv(3, 0, buf), buf] }
try("its end, recv_nonblock") { [peer.recv_nonblock(3, 0, buf), buf] }

# a splat, a receiver known at run time, a buffer held elsewhere
args = [10, 0, buf]
try("a splat") { a.send("splat", 0); b.recv(*args); buf }
try("a splat of two") { a.send("splat two", 0); b.recvfrom(*[5, 0])[0] }
try("a splat, recv_nonblock") { a.send("splat nb", 0); b.recv_nonblock(*[10]) }
[b, nil].compact.each do |sock|
  try("run time") { a.send("run time", 0); sock.recv(10, 0, buf); buf }
end
held = { buffer: +"" }
try("in a Hash") { a.send("held", 0); b.recv(10, 0, held[:buffer]); held }
class Reader
  def initialize(sock) = (@sock, @buffer = sock, +"")
  attr_reader :buffer
  def fill = @sock.recv(16, 0, @buffer)
end
reader = Reader.new(b)
try("in an object") { a.send("ivar", 0); reader.fill; reader.buffer }
