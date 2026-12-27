# Socket#sysaccept answers [descriptor, Addrinfo], TCPServer's and
# UNIXServer's the descriptor alone; setsockopt takes a Socket::Option or a
# String of any length; connect, connect_nonblock, bind and send take an
# Addrinfo as the address.
require 'socket'
require 'tmpdir'

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue SystemCallError, ArgumentError, TypeError, NoMethodError, RangeError => e
  puts "#{name}: #{e.class}: #{e.message.lines.first.to_s.chomp}"
end

srv = Socket.new(:INET, :STREAM)
try("unbound") { srv.sysaccept }
srv.bind(Addrinfo.tcp("127.0.0.1", 0))
try("not listening") { srv.sysaccept }
srv.listen(5)
addr = srv.local_address

c = Socket.new(:INET, :STREAM)
p c.connect(addr)
fd, peer = srv.sysaccept
p fd.is_a?(Integer), fd != c.fileno, peer.class, peer.ip_address, peer.ip_port == c.local_address.ip_port
conn = Socket.for_fd(fd)
c.write("hi")
p conn.recv(2)
conn.close
c.close

late = Socket.new(:INET, :STREAM)
t = Thread.new { srv.sysaccept }
late.connect(addr)
got = t.value
p got.size, got[1].ip_address
p got[1].instance_of?(Addrinfo), peer.instance_of?(Addrinfo)
IO.for_fd(got[0]).close
late.close

tcp = TCPServer.new("127.0.0.1", 0)
tc = TCPSocket.new("127.0.0.1", tcp.addr[1])
tfd = tcp.sysaccept
p tfd.is_a?(Integer), tfd != tc.fileno
IO.for_fd(tfd).close
[tcp, tc].each { |s| s.close }

Dir.mktmpdir do |dir|
  path = dir + "/s"
  us = UNIXServer.new(path)
  uc = UNIXSocket.new(path)
  boxed = [us, 1]
  ufd = boxed[0].sysaccept
  p ufd.is_a?(Integer)
  IO.for_fd(ufd).close
  uc.close
  us.close
end
try("a file") { File.open(__FILE__) { |f| [f, 1][0].sysaccept } }

# connect_nonblock
nb = Socket.new(:INET, :STREAM)
# (a loopback connect may be done at once, or by the second call)
first = begin
  nb.connect_nonblock(addr)
rescue IO::WaitWritable => e
  IO.select(nil, [nb])
  e.class
end
p first == 0 || first == IO::EINPROGRESSWaitWritable
again = begin
  nb.connect_nonblock(addr)
rescue Errno::EISCONN => e
  e.class
end
p again == 0 || again == Errno::EISCONN
p nb.connect_nonblock(addr, exception: false)
nb.close
nb = Socket.new(:INET, :STREAM)
r = nb.connect_nonblock([addr, 1][0], exception: [false, 1][0])
p [0, :wait_writable].include?(r)
nb.close
nb = Socket.new(:INET, :STREAM)
try("no address") { nb.connect_nonblock(nil) }
try("an Integer") { nb.connect_nonblock([1, "x"][0]) }

# setsockopt
o = nb
try("linger") { o.setsockopt(Socket::SOL_SOCKET, Socket::SO_LINGER, [64, 64].pack("ii")) }
p o.getsockopt(Socket::SOL_SOCKET, Socket::SO_LINGER).to_s.unpack("ii").last
try("int linger") { o.setsockopt(Socket::SOL_SOCKET, Socket::SO_LINGER, 0) }
try("empty") { o.setsockopt(:SOCKET, :OOBINLINE, "") }
try("short") { o.setsockopt(:SOCKET, :OOBINLINE, "bla") }
try("four bytes") { o.setsockopt("SOCKET", "OOBINLINE", "blah") }
p o.getsockopt(:SOCKET, :OOBINLINE).bool
try("false") { o.setsockopt(:SOCKET, :OOBINLINE, false) }
p o.getsockopt(:SOCKET, :OOBINLINE).bool
try("nil") { o.setsockopt(:SOCKET, :SNDBUF, nil) }
try("Symbol") { o.setsockopt(:SOCKET, :SNDBUF, :a) }
try("Float") { o.setsockopt(:SOCKET, :SNDBUF, 1.5) }
try("option") { o.setsockopt(Socket::Option.bool(:INET, :SOCKET, :KEEPALIVE, true)) }
p o.getsockopt(:SOCKET, :KEEPALIVE).bool
try("ttl") { o.setsockopt(Socket::Option.int(:INET, :IP, :TTL, 200)) }
p o.getsockopt(:IP, :TTL).int
try("linger option") { o.setsockopt(Socket::Option.linger(true, 10)) }
p o.getsockopt(:SOCKET, :LINGER).linger
try("two") { o.setsockopt(Socket::Option.bool(:INET, :SOCKET, :KEEPALIVE, true), :REUSEADDR) }
try("three") { o.setsockopt(Socket::Option.bool(:INET, :SOCKET, :KEEPALIVE, true), :REUSEADDR, true) }
b = [o, 1]
try("boxed") { b[0].setsockopt(:SOCKET, :OOBINLINE, true) }
try("boxed option") { b[0].setsockopt(Socket::Option.bool(:INET, :SOCKET, :KEEPALIVE, false)) }
try("boxed bytes") { b[0].setsockopt(:SOCKET, :LINGER, [1, 7].pack("ii")) }
p o.getsockopt(:SOCKET, :LINGER).linger, o.getsockopt(:SOCKET, :KEEPALIVE).bool

# send to an Addrinfo, with flags that convert
class Flags
  def to_int = 0
end
rx = Socket.new(:INET, :DGRAM)
rx.bind(Addrinfo.udp("127.0.0.1", 0))
tx = Socket.new(:INET, :DGRAM)
p tx.send("one", 0, rx.local_address)
p rx.recv(10)
p tx.send("two", Flags.new, rx.getsockname)
p rx.recv(10)
p tx.send("four", 0, [rx.local_address, 1][0])
p rx.recv(10)
p tx.send("five", 0, [rx.getsockname, 1][0])
p rx.recv(10)
tx.connect(rx.local_address)
p tx.send("three", Flags.new)
p rx.recv(10)
p tx.send("six", 0, [nil, 1][0])
p rx.recv(10)
[rx, tx, nb, srv].each { |s| s.close }
