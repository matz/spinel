# TCPSocket.new(host, port, local_host, local_port): the socket is bound to
# the local address before it connects. No local host is the loopback, and no
# local port one the system picks; an address that cannot be bound is named in
# bind(2)'s error.
require "socket"

# (macOS says "Can't assign")
def told(e) = e.message.sub("Can't assign", "Cannot assign")

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue SocketError, SystemCallError, TypeError => e
  puts "#{label}: #{e.class}#{": #{told(e)}" unless e.is_a?(SocketError)}"
end

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
unused = lambda do
  s = TCPServer.new("127.0.0.1", 0)
  s.addr[1].tap { s.close }
end

try("both") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", 0).addr[3] }
try("a host") { TCPSocket.new("127.0.0.1", port, "127.0.0.1").addr[3] }
q = unused.call
try("a port") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", q).addr[1] == q }
q = unused.call
try("no host") { TCPSocket.new("127.0.0.1", port, nil, q).addr.then { |a| [a[1] == q, a[3]] } }
try("neither") { TCPSocket.new("127.0.0.1", port, nil, nil).addr[3] }
try("a String port") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", "0").addr[3] }
try("an Integer host") { TCPSocket.new("127.0.0.1", port, Socket::INADDR_LOOPBACK, nil).addr[3] }
try("the wildcard") { TCPSocket.new("127.0.0.1", port, "", nil).addr[3] }
q = unused.call
try("a timeout") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", q, connect_timeout: 5).addr[1] == q }
q = unused.call
try("open") { TCPSocket.open("127.0.0.1", port, "127.0.0.1", q) { |s| s.addr[1] == q } }
q = unused.call
try("what the server sees") do
  client = TCPSocket.new("127.0.0.1", port, "127.0.0.1", q)
  seen = nil
  seen = server.accept.peeraddr[1] until seen == q
  client.peeraddr[1] == port
end

# (192.0.2.0/24 is for documentation: no interface has it)
try("not ours") { TCPSocket.new("127.0.0.1", port, "192.0.2.1", 0) }
try("not ours, timed") { TCPSocket.new("127.0.0.1", port, "192.0.2.1", 1234, connect_timeout: 5) }
try("no such name") { TCPSocket.new("127.0.0.1", port, "no.such.host.invalid", 0) }
try("a Float") { TCPSocket.new("127.0.0.1", port, 1.5, 0) }
begin
  TCPSocket.new("127.0.0.1", port, "127.0.0.1", port)
rescue Errno::EADDRINUSE => e
  puts e.message.sub(port.to_s, "PORT")
end

# a failed connect is still told as one
closed = unused.call
begin
  TCPSocket.new("127.0.0.1", closed, "127.0.0.1", 0)
rescue Errno::ECONNREFUSED => e
  puts e.message.sub(closed.to_s, "PORT")
end
begin
  TCPSocket.new("192.0.2.1", 1, "192.0.2.1", 0)
rescue Errno::EADDRNOTAVAIL => e
  puts told(e)
end
begin
  TCPSocket.new("127.0.0.1", closed)
rescue Errno::ECONNREFUSED => e
  puts e.message.sub(closed.to_s, "PORT")
end

# each argument is evaluated once, in order
def say(value)
  puts "evaluated #{value.inspect}"
  value
end
p TCPSocket.new(say("127.0.0.1"), port, say("127.0.0.1"), say(0)).addr[3]
