# UNIXServer#path, UNIXSocket#path, #addr and #peeraddr name the bound path
require "socket"

class Listener
  def initialize(path) = @socket = UNIXServer.new(path)
  attr_reader :socket

  def stop
    path = @socket.path
    @socket.close
    File.delete(path)
    @socket.path
  rescue IOError => e
    p e.message
  end
end

path = "unix_path_addr_#{Process.pid}.sock"
l = Listener.new(path)
server = l.socket
p server.path == path
p server.path.length == path.length
p server.addr == ["AF_UNIX", path]
begin
  server.peeraddr
rescue SystemCallError => e
  # (the errno's text is the platform's strerror: "Socket is not connected"
  # on macOS and the BSDs, "Transport endpoint is not connected" on Linux)
  p e.class, e.message == "#{Errno::ENOTCONN.new.message} - getpeername(2) for #{path}"
end

c = UNIXSocket.new(path)
s = server.accept
p c.path
p c.addr
p c.peeraddr == ["AF_UNIX", path]
p s.path == path
p s.addr == ["AF_UNIX", path]
p s.peeraddr

# a receiver of more than one kind
[server, c, 1].each do |x|
  p x.path.sub(path, "path") rescue p $!.class
end

c.close
s.close
l.stop
p File.exist?(path)
server2 = UNIXServer.new(path)
p server2.path == path
server2.close
File.delete(path)
p File.exist?(path)

# a path that fills sun_path (104 bytes on macOS, 108 on Linux) with no NUL
# after it, and one past the limit
[104, 110].each do |n|
  long = "L#{Process.pid}_"
  long += "x" * (n - long.size)
  begin
    s = UNIXServer.new(long)
    c = UNIXSocket.new(long)
    x = s.accept
    p [n, s.path == long, x.path == long, c.peeraddr == ["AF_UNIX", long]]
    [c, x, s].each(&:close)
    File.delete(long)
  rescue ArgumentError => e
    p [n, e.message.gsub(/\d+/, "N")]
  end
end
