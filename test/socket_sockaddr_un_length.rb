require "socket"

# Socket.sockaddr_un packs the whole struct, as CRuby does, whatever the
# path's length
a = Socket.sockaddr_un("/tmp/x")
b = Socket.sockaddr_un("/tmp/a-longer-path")
p a.bytesize == b.bytesize
p a.bytesize > 100
p a.encoding
p Socket.unpack_sockaddr_un(a)
p Addrinfo.unix("/tmp/x").to_sockaddr == a
begin
  Socket.sockaddr_un("a" * 200)
rescue ArgumentError => e
  p e.message.start_with?("too long unix socket path (200 bytes given but ")
end

# the packed form still binds and connects
path = "/tmp/spinel-sockaddr-un-#{$$}"
begin
  srv = Socket.new(:UNIX, :STREAM)
  srv.bind(Socket.sockaddr_un(path))
  srv.listen(1)
  c = Socket.new(:UNIX, :STREAM)
  c.connect(Socket.sockaddr_un(path))
  s, = srv.accept
  c.write("ok")
  p s.read(2)
  [s, c, srv].each(&:close)
ensure
  File.delete(path) if File.exist?(path)
end
