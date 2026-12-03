require "socket"

# Socket#accept answers [Socket, Addrinfo]; a TCPServer's in the same
# program still answers the connection alone
srv = Socket.new(:INET, :STREAM)
srv.bind(Socket.sockaddr_in(0, "127.0.0.1"))
srv.listen(4)
c = Socket.new(:INET, :STREAM)
c.connect(srv.local_address.to_sockaddr)
r = srv.accept
p r.class
p r.size
conn, ai = r
p [conn.class, ai.class]
p ai.inspect.sub(/:\d+/, ":PORT")
p [ai.ip_address, ai.ip_port == c.local_address.ip_port, ai.socktype == Socket::SOCK_STREAM]
c.write("hi")
p conn.read(2)

c2 = Socket.new(:INET, :STREAM)
c2.connect(srv.local_address.to_sockaddr)
IO.select([srv])
p srv.accept_nonblock.map(&:class)
p srv.accept_nonblock(exception: false)
c3 = Socket.new(:INET, :STREAM)
c3.connect(srv.local_address.to_sockaddr)
IO.select([srv])
s3, a3 = srv.accept_nonblock(exception: false)
p [s3.class, a3.class]

t = TCPServer.new("127.0.0.1", 0)
tc = TCPSocket.new("127.0.0.1", t.addr[1])
ta = t.accept
p ta.class
tc.write("tcp")
p ta.read(3)
tc2 = TCPSocket.new("127.0.0.1", t.addr[1])
IO.select([t])
p t.accept_nonblock.class

# a UNIX Socket server names an unbound client by an empty path
path = "/tmp/spinel-accept-pair-#{$$}"
begin
  us = Socket.new(:UNIX, :STREAM)
  us.bind(Socket.sockaddr_un(path))
  us.listen(1)
  uc = Socket.new(:UNIX, :STREAM)
  uc.connect(Socket.sockaddr_un(path))
  uconn, uai = us.accept
  p [uconn.class, uai]
ensure
  File.delete(path) if File.exist?(path)
end

# a server handed around is told apart at run time
def take(server)
  server.accept
end
c4 = Socket.new(:INET, :STREAM)
c4.connect(srv.local_address.to_sockaddr)
p take(srv).map(&:class)
TCPSocket.new("127.0.0.1", t.addr[1])
p take(t).class
