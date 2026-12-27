# spinel: int64
# BasicSocket#recvmsg, #sendmsg and their _nonblock forms: the message, the
# sender's Addrinfo and the flags; a message longer than the first buffer; a
# destination; the would-block answers; and the errors in CRuby's order.
require "socket"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue IOError, SystemCallError, ArgumentError, TypeError, RangeError, NoMethodError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

# a connected stream names no sender
a, b = Socket.pair(:UNIX, :STREAM)
p b.sendmsg("hello")
message, from, flags = a.recvmsg
p message, message.encoding, from, flags.class
p from.afamily == Socket::AF_UNSPEC, from.pfamily, from.socktype == Socket::SOCK_STREAM, from.to_sockaddr
b.sendmsg("hello", 0, nil)
p a.recvmsg(2)[0], a.recvmsg(3, Socket::MSG_PEEK)[0], a.recvmsg(3, 0, 0)[0], a.recvmsg_nonblock(exception: false)
b.write("x")
p a.recvmsg(0), a.recvmsg.size

# arguments
try("negative") { a.recvmsg(-1) }
try("wide flags") { a.recvmsg(1, 1 << 40) }
try("nil flags") { a.recvmsg(1, nil) }
try("length") { a.recvmsg_nonblock("x") }
list = [1, 2, 3, 4]
try("count") { a.recvmsg(*list) }
none = []
try("no message") { b.sendmsg(*none) }
try("symbol") { b.sendmsg(:abc) }
try("destination") { b.sendmsg("abc", 0, 5) }
try("nil send flags") { b.sendmsg("abc", nil) }
opts = { scm_rights: false }
p a.recvmsg(**opts)[0]

# would block
try("empty") { a.recvmsg_nonblock }
begin
  a.recvmsg_nonblock(10)
rescue IO::WaitReadable => e
  p e.class
end
try("full") { loop { b.sendmsg_nonblock("z" * 100_000) } }
p b.sendmsg_nonblock("z" * 100_000, exception: false)
a.recvmsg(10_000_000) until a.recvmsg_nonblock(1, Socket::MSG_PEEK, exception: false) == :wait_readable
p b.sendmsg_nonblock("ok", exception: false)
p a.recvmsg_nonblock(exception: false, scm_rights: false)[0]

# bytes a read already holds
b.write("line\nrest")
a.gets
try("buffered") { a.recvmsg }
a.read(4)

# the end of a stream
b.close
p a.recvmsg, a.recvmsg_nonblock(exception: false)
try("no peer") { a.sendmsg("x") }
a.close
try("closed recvmsg") { a.recvmsg }
try("closed sendmsg") { a.sendmsg("x") }

# datagrams: the buffer grows to the message, or a length cuts it
server = UDPSocket.new
server.bind("127.0.0.1", 0)
client = UDPSocket.new
client.bind("127.0.0.1", 0)
address = server.connect_address
p client.sendmsg("q" * 9_000, 0, address)
message, from, flags = server.recvmsg
p message == "q" * 9_000, from.class, from.ip_address, from.ip_port == client.addr[1], flags & Socket::MSG_TRUNC
p from.inspect.sub(/:\d+/, ":port")
client.sendmsg("cut short", 0, address.to_sockaddr)
message, _, flags = server.recvmsg(3)
p message, flags & Socket::MSG_TRUNC == Socket::MSG_TRUNC
p server.recvmsg_nonblock(exception: false)
client.sendmsg("", 0, address)
p server.recvmsg[0]
client.sendmsg("peek", 0, address)
p server.recvmsg(nil, Socket::MSG_PEEK)[0], server.recvmsg[0]
client.connect("127.0.0.1", server.addr[1])
p client.sendmsg_nonblock("connected")
[server].each { |s| p s.recvmsg[0] }
p [client].first.sendmsg("boxed")
IO.select([server], nil, nil, 5)   # (macOS delivers it a little later)
p [server].first.recvmsg_nonblock[0]
begin
  UDPSocket.new.sendmsg("nowhere")
rescue Errno::EDESTADDRREQ, Errno::ENOTCONN
  puts "no destination"
end

# a blocked call lets other threads run, and a close or a timeout ends it
order = []
reader = Thread.new { order << server.recvmsg[0] }
3.times { |i| order << i; sleep 0.02 }
client.sendmsg("late")
reader.join
p order

x, y = UNIXSocket.pair
big = "m" * 3_000_000
writer = Thread.new do
  left = big
  left = left.byteslice(x.sendmsg(left)..) until left.empty?
  x.close
end
got = 0
while (r = y.recvmsg(65_536))
  got += r[0].bytesize
  GC.start if got < 200_000
end
writer.join
p got

waiter = Thread.new do
  server.recvmsg
rescue IOError => e
  puts "#{e.class}: #{e.message}"
end
sleep 0.1
server.close
waiter.join

z, w = UNIXSocket.pair
z.timeout = 0.05
begin
  z.recvmsg
rescue IO::TimeoutError => e
  p e.class
end
begin
  loop { z.sendmsg("t" * 100_000) }
rescue IO::TimeoutError => e
  p e.class
end
p [z, w].map { |s| s.respond_to?(:recvmsg) && s.respond_to?(:sendmsg_nonblock) }
