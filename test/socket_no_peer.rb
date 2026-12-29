# spinel: int64
# spinel: ipv6
# #peeraddr and #remote_address of a socket with no peer raise ENOTCONN, as
# #getpeername does, and UDPSocket.new reports a family it cannot open.
require "socket"
require "tmpdir"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue SystemCallError, SocketError, RangeError => e
  puts "#{label}: #{e.class}: #{e.message.sub(/\A.* - (?=\w+\(2\))/, "")}"
end

server = TCPServer.new("127.0.0.1", 0)
udp = UDPSocket.new
[server, udp].each do |socket|
  try("peeraddr") { socket.peeraddr }
  try("peeraddr(true)") { socket.peeraddr(true) }
  try("remote_address") { socket.remote_address }
  try("getpeername") { socket.getpeername }
  try("local_address") { socket.local_address.ip_address }
end

udp.connect("127.0.0.1", server.addr[1])
try("connected") { udp.peeraddr.values_at(0, 2, 3) }
try("connected") { udp.remote_address.ip_address }

client = TCPSocket.new("127.0.0.1", server.addr[1])
accepted = server.accept
try("client") { client.peeraddr[1] == server.addr[1] }
try("accepted") { accepted.remote_address.ip_port == client.addr[1] }

Dir.mktmpdir do |dir|
  unix = UNIXServer.new("#{dir}/s")
  try("UNIXServer") { unix.remote_address }
  peer = UNIXSocket.new("#{dir}/s")
  try("UNIXSocket") { peer.remote_address.unix_path == "#{dir}/s" }
  try("its other end") { unix.accept.remote_address.unix_path }
end
try("pair") { UNIXSocket.pair[0].remote_address.unix? }

try("default") { UDPSocket.new.addr[0] }
try("INET6") { UDPSocket.new(Socket::AF_INET6).addr[0] }
[-1, 9999].each do |family|
  UDPSocket.new(family)
rescue Errno::EAFNOSUPPORT, Errno::EPROTONOSUPPORT => e
  puts "family #{family}: #{e.message[/ - .*/]}"
end
try("family 2**40") { UDPSocket.new(2**40).addr }
