# Socket.tcp with connect_timeout and the block forms of tcp and unix.
require "socket"
require "tmpdir"
server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
socket = Socket.tcp("127.0.0.1", port, connect_timeout: 2)
peer = server.accept
peer.write "hi"
peer.close
p socket.class, socket.read
socket.close
kept = nil
p Socket.tcp("127.0.0.1", port, connect_timeout: nil) { |s| kept = s; s.closed? }, kept.closed?
server.accept.close
begin
  Socket.tcp("127.0.0.1", port) { |s| kept = s; raise "stop" }
rescue RuntimeError => e
  p e.message, kept.closed?
end
server.accept.close
server.close
Dir.mktmpdir do |dir|
  path = File.join(dir, "listener")
  listener = UNIXServer.new(path)
  p Socket.unix(path) { |s| kept = s; :done }, kept.closed?
  listener.close
end
