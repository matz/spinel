# Socket#accept and #accept_nonblock answer [Socket, Addrinfo]; a TCPServer's
# answer the socket alone.
require "socket"

srv = Socket.new(:INET, :STREAM)
srv.bind(Socket.sockaddr_in(0, "127.0.0.1"))
srv.listen(2)
c1 = Socket.new(:INET, :STREAM)
c1.connect(srv.local_address.to_sockaddr)
pair = srv.accept
p [pair.class, pair.size, pair[0].class, pair[1].class]
p pair[1].ip_address
c1.write("one")
p pair[0].read(3)

c2 = Socket.new(:INET, :STREAM)
c2.connect(srv.local_address.to_sockaddr)
IO.select([srv], nil, nil, 5)
pair2 = srv.accept_nonblock
p [pair2.class, pair2[0].class, pair2[1].class]
p srv.accept_nonblock(exception: false)

tcp = TCPServer.new("127.0.0.1", 0)
c3 = TCPSocket.new("127.0.0.1", tcp.addr[1])
p tcp.accept.class
[c1, c2, c3, pair[0], pair2[0], srv, tcp].each(&:close)
