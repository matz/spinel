require "socket"

# Socket#recvfrom pairs the bytes with an Addrinfo of the sender
s = Socket.new(:INET, :DGRAM)
s.bind(Socket.sockaddr_in(0, "127.0.0.1"))
u = UDPSocket.new
u.bind("127.0.0.1", 0)
u.send("x", 0, s.local_address.to_sockaddr)
r = s.recvfrom(5)
p r[0]
ai = r[1]
p ai.class
p [ai.ip_address, ai.ip_port == u.local_address.ip_port, ai.afamily == Socket::AF_INET,
   ai.socktype == Socket::SOCK_DGRAM, ai.ip?, ai.ipv4?, ai.unix?]
p ai.inspect.sub(/:\d+/, ":PORT")
p ai.to_sockaddr == u.local_address.to_sockaddr
u.send("", 0, s.local_address.to_sockaddr)
data, from = s.recvfrom(5)
p [data, from.class]

# a connected stream reports no sender: an empty-sockaddr Addrinfo, and
# nil once the peer has closed
srv = Socket.new(:INET, :STREAM)
srv.bind(Socket.sockaddr_in(0, "127.0.0.1"))
srv.listen(1)
c = Socket.new(:INET, :STREAM)
c.connect(srv.local_address.to_sockaddr)
a, = srv.accept
c.write("hi")
r = a.recvfrom(5)
p r
p [r[1].afamily, r[1].socktype == Socket::SOCK_STREAM, r[1].to_sockaddr, r[1].ip?, r[1].unix?]
c.close
p a.recvfrom(5)

# a socket pair's sender is unbound (Linux reports no address, macOS an
# empty AF_UNIX path: either way not an IP one)
x, y = Socket.pair(:UNIX, :DGRAM)
x.send("ud", 0)
r = y.recvfrom(5)
p [r[0], r[1].ip?]
x, y = Socket.pair(:UNIX, :STREAM)
x.write("us")
p y.recvfrom(5)
x.close
p y.recvfrom(5)
