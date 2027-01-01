# spinel: int64
# A service's name is looked up for the socket's type: one that only UDP has is no port of a TCPSocket or TCPServer.
# A local port of any negative number is refused, and a timeout that is an object is read after the host converts.
require "socket"
class Host
  def to_str = "127.0.#{"0"}.1"
end
def try(what)
  puts "#{what}: #{yield}"
rescue Socket::ResolutionError => e
  puts "#{what}: #{e.class}"
end
server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]

rows = File.exist?("/etc/services") ? File.binread("/etc/services").lines.map { |l| l.sub(/#.*/, "").split } : []
# (a row is a name, port/protocol, then the name's aliases)
tcp = rows.select { |r| r[1].to_s.end_with?("/tcp") }.flat_map { |r| [r[0]] + r.drop(2) }
name = rows.select { |r| r[1].to_s.end_with?("/udp") && !tcp.include?(r[0]) }.map { |r| r[0] }[0] || "no-such-service"
try("TCPSocket") { TCPSocket.new("127.0.0.1", name) }
try("with a timeout") { TCPSocket.new("127.0.0.1", name, connect_timeout: 1) }
try("the local port") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", name) }
try("TCPServer") { TCPServer.new("127.0.0.1", name) }

[-1, -2147483647, -2147483648].each { |n| try(n) { TCPSocket.new("127.0.0.1", port, "127.0.0.1", n) } }
try("a Rational timeout") { TCPSocket.new(Host.new, port, connect_timeout: Rational(5, 2)).remote_address.ip_port == port }
