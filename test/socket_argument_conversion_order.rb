# A socket call takes the host's bytes before it converts the port, whose to_str may change the String.
# TCPSocket.new reads connect_timeout: after the host, the port, the local host and the local port
# (fast_fallback: false, because CRuby converts some of them once more ahead of a fast fallback).
require "socket"
class Port
  def initialize(host, port)
    @host = host
    @port = port
  end
  def to_str
    @host.setbyte(8, 50)
    @port
  end
end
class Bad
  def initialize(name) = @name = name
  def to_str = raise("converting #{@name}")
end
def try(what)
  puts "#{what}: #{yield}"
rescue RuntimeError, ArgumentError => e
  puts "#{what}: #{e.class} #{e.message}"
end
def host = "127.0.0.1".dup

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
try("TCPServer") { h = host; s = TCPServer.new(h, Port.new(h, "0")); "#{s.addr[3]}, then #{h}" }
try("TCPSocket") { h = host; TCPSocket.new(h, Port.new(h, port.to_s), fast_fallback: false).remote_address.ip_address }
try("UDPSocket#bind") { h = host; u = UDPSocket.new; u.bind(h, Port.new(h, "0")); u.addr[3] }
try("Socket.sockaddr_in") { h = host; Socket.unpack_sockaddr_in(Socket.sockaddr_in(Port.new(h, "80"), h)).inspect }
try("Addrinfo.getaddrinfo") { h = host; Addrinfo.getaddrinfo(h, Port.new(h, "80"), nil, :STREAM)[0].ip_address }
try("Addrinfo.tcp") { h = host; Addrinfo.tcp(h, Port.new(h, "80")).ip_address }
try("Addrinfo#family_addrinfo") { h = host; Addrinfo.tcp(h, 1).family_addrinfo(h, Port.new(h, "80")).ip_address }

try("host") { TCPSocket.new(Bad.new("host"), Bad.new("port"), connect_timeout: -1, fast_fallback: false) }
try("port") { TCPSocket.new("127.0.0.1", Bad.new("port"), Bad.new("local host"), 0, connect_timeout: -1, fast_fallback: false) }
try("local host") { TCPSocket.new("127.0.0.1", port, Bad.new("local host"), Bad.new("local port"), connect_timeout: -1, fast_fallback: false) }
try("local port") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", Bad.new("local port"), connect_timeout: -1, fast_fallback: false) }
try("timeout") { TCPSocket.new("127.0.0.1", port, "127.0.0.1", 0, connect_timeout: -1, fast_fallback: false) }
