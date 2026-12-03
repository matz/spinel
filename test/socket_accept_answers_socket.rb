require "socket"

# Socket#accept and #accept_nonblock answer a Socket, not a TCPSocket
srv = Socket.new(:INET, :STREAM)
srv.bind(Socket.sockaddr_in(0, "127.0.0.1"))
srv.listen(2)
c1 = Socket.new(:INET, :STREAM)
c1.connect(srv.local_address.to_sockaddr)
a, = srv.accept
p [a.class, a.is_a?(Socket), a.is_a?(IPSocket)]
c1.write("one")
p a.read(3)
c2 = Socket.new(:INET, :STREAM)
c2.connect(srv.local_address.to_sockaddr)
IO.select([srv])
b, _ = srv.accept_nonblock
p b.class
b.write("two")
p c2.read(3)
[a, b, c1, c2, srv].each(&:close)
