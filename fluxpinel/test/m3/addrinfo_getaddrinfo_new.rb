# Addrinfo.getaddrinfo and Addrinfo.new, also through a module prepended
# to the singleton class (Discourse patches getaddrinfo this way)
require "socket"

list = Addrinfo.getaddrinfo("127.0.0.1", 80, nil, :STREAM)
p list.size, list[0].class, list[0].ip_address, list[0].ip_port, list[0].socktype == Socket::SOCK_STREAM
p Addrinfo.getaddrinfo("127.0.0.1", 8080, Socket::AF_INET, Socket::SOCK_DGRAM).map(&:inspect)
p Addrinfo.getaddrinfo("127.0.0.1", 80, nil, :STREAM, timeout: nil).map(&:ip_address)

a = Addrinfo.new(Socket.sockaddr_in(443, "127.0.0.1"), Socket::AF_INET, Socket::SOCK_STREAM, 6)
p a.ip_address, a.ip_port, a.protocol, a.inspect

module Patch
  def getaddrinfo(node, service, family = nil, *args, **kw)
    return super unless node == "token"
    [Addrinfo.tcp("127.0.0.2", service)]
  end
end
Addrinfo.singleton_class.prepend(Patch)
p Addrinfo.getaddrinfo("token", 80).map(&:ip_address)
p Addrinfo.getaddrinfo("127.0.0.1", 80, nil, :STREAM).map(&:ip_address)
p Addrinfo.getaddrinfo("127.0.0.1", "80", nil, :STREAM).map(&:ip_port)
p Addrinfo.new(["AF_INET", 80, "127.0.0.1", "127.0.0.1"], nil, Socket::SOCK_STREAM).inspect
begin
  Addrinfo.getaddrinfo("127.0.0.1", 80, other: true)
rescue ArgumentError => e
  p e.message
end
