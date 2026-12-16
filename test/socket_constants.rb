require "socket"
p(Socket::SOL_SOCKET.is_a?(Integer))
p(Socket::SO_KEEPALIVE.is_a?(Integer))
p(Socket::IPPROTO_TCP.is_a?(Integer))
if RUBY_PLATFORM.include?("darwin")
  p(!Socket.const_defined?(:TCP_KEEPIDLE) && Socket::TCP_KEEPALIVE.is_a?(Integer))
  p(defined?(Socket::IPV6_PKTINFO) == "constant" && Socket::IPV6_RECVPKTINFO.is_a?(Integer))
else
  p(Socket::TCP_KEEPIDLE.is_a?(Integer))
  p(Socket.const_defined?(:IPV6_PKTINFO) == !!defined?(Socket::IPV6_PKTINFO))
end
p(Socket::TCP_KEEPINTVL.is_a?(Integer))
p(Socket::TCP_KEEPCNT.is_a?(Integer))
p(Socket::SO_RCVTIMEO.is_a?(Integer))
p(Socket::SO_SNDTIMEO.is_a?(Integer))
p(Socket::IPPROTO_IPV6.is_a?(Integer))
p(Socket::MSG_PEEK.is_a?(Integer))
p(Socket::SOCK_RAW.is_a?(Integer))
p(Socket::AF_UNSPEC == 0)

srv = TCPServer.new("127.0.0.1", 0)
port = srv.addr[1]
cli = TCPSocket.new("127.0.0.1", port)
cli.setsockopt(Socket::SOL_SOCKET, Socket::SO_KEEPALIVE, 1)
p cli.getsockopt(Socket::SOL_SOCKET, Socket::SO_KEEPALIVE).int != 0
cli.close
srv.close
