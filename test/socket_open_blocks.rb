# The calls that connect or listen and hand a block the Socket: Socket.tcp,
# Socket.unix, and Addrinfo's #connect, #connect_from, #connect_to, #listen
# and #bind. The block's value is answered, and the socket closed after it.
# Socket.tcp also takes a local address and connect_timeout:.
require "socket"
require "tmpdir"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue SystemCallError, SocketError, ArgumentError, TypeError, RuntimeError => e
  # (the system's words: macOS says "Can't assign")
  puts "#{label}: #{e.class}#{": #{e.message.sub("Can't assign", "Cannot assign")}" unless e.is_a?(Socket::ResolutionError)}"
end

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
kept = nil

puts "-- Socket.tcp"
try("a block") { Socket.tcp("127.0.0.1", port) { |s| kept = s; [s.class, s.closed?, s.remote_address.ip_port == port] } }
p kept.closed?
try("one that closes it") { Socket.tcp("127.0.0.1", port) { |s| s.close; :closed } }
try("one that raises") { Socket.tcp("127.0.0.1", port) { |s| kept = s; raise "from the block" } }
p kept.closed?
def leave(port) = Socket.tcp("127.0.0.1", port) { |s| return s }
p leave(port).closed?
try("one that breaks") { Socket.tcp("127.0.0.1", port) { |s| break 5 } }
try("a local host") { Socket.tcp("127.0.0.1", port, "127.0.0.1").local_address.ip_address }
try("a local address") { Socket.tcp("127.0.0.1", port, "127.0.0.1", 0) { |s| s.local_address.ip_address } }
try("a local port") { Socket.tcp("127.0.0.1", port, nil, 0).local_address.ip_address }
try("neither") { Socket.tcp("127.0.0.1", port, nil, nil).local_address.ip_address }
try("a timeout") { Socket.tcp("127.0.0.1", port, connect_timeout: 5).class }
try("both") { Socket.tcp("127.0.0.1", port, "127.0.0.1", "0", connect_timeout: 5) { |s| s.class } }
try("no limit") { Socket.tcp("127.0.0.1", port, connect_timeout: nil).class }
try("a String timeout") { Socket.tcp("127.0.0.1", port, connect_timeout: "x") }
try("a negative one") { Socket.tcp("127.0.0.1", port, connect_timeout: -1) }
try("not ours") { Socket.tcp("127.0.0.1", port, "192.0.2.1", 0) }
try("another family") { Socket.tcp("127.0.0.1", port, "::1", 0) }
try("no such local name") { Socket.tcp("127.0.0.1", port, "no.such.host.invalid", 0) }

puts "-- Socket.unix"
Dir.mktmpdir do |dir|
  path = "#{dir}/s"
  UNIXServer.open(path) do
    try("a block") { Socket.unix(path) { |s| kept = s; [s.class, s.remote_address.unix_path == path] } }
    p kept.closed?
  end
end

puts "-- Addrinfo"
address = Addrinfo.tcp("127.0.0.1", port)
try("connect") { address.connect { |s| kept = s; [s.class, s.remote_address.ip_port == port] } }
p kept.closed?
try("connect, timed") { address.connect(timeout: 5) { |s| s.class } }
try("connect_from") { address.connect_from("127.0.0.1", 0) { |s| s.local_address.ip_address } }
try("connect_to") { Addrinfo.tcp("127.0.0.1", 0).connect_to("127.0.0.1", port) { |s| s.remote_address.ip_port == port } }
try("listen") { Addrinfo.tcp("127.0.0.1", 0).listen { |s| kept = s; s.local_address.ip_address } }
p kept.closed?
try("listen, with a backlog") { Addrinfo.tcp("127.0.0.1", 0).listen(3) { |s| s.class } }
try("bind") { Addrinfo.udp("127.0.0.1", 0).bind { |s| s.local_address.ip_address } }
class Peer
  def initialize(address) = @address = address
  def greet = @address.connect { |s| s.write("hi") }
end
try("in an ivar") { Peer.new(address).greet }
[address, nil].compact.each { |a| try("at run time") { a.connect { |s| s.class } } }

# Socket's own of these names take no block
socket = Socket.new(:INET, :STREAM)
try("Socket#connect") { socket.connect(address) { |s| p s } }

# a block that is nil at run time leaves the call without one
none = nil
try("a nil block") { address.connect(&none).closed? }
try("a nil block") { Socket.tcp("127.0.0.1", port, &none).closed? }
shown = ->(s) { s.class }
try("a Proc") { address.connect(&shown) }
try("a Proc") { Socket.tcp("127.0.0.1", port, &shown) }
