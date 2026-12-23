# SSLSocket#connect must park the thread while it waits for its peer.
# A worker stuck inside SSL_connect cannot reach a safepoint, so a
# collection on another thread would wait for that same peer.
require "openssl"
require "socket"

srv = TCPServer.new("127.0.0.1", 0)
cli = TCPSocket.new("127.0.0.1", srv.addr[1])
peer = srv.accept

t = Thread.new do
  ssl = OpenSSL::SSL::SSLSocket.new(cli)
  begin
    ssl.connect
    "connected"
  rescue StandardError
    "connect failed when the peer closed"
  end
end

# Wait for the ClientHello, then leave it unanswered. The main thread
# must be able to finish a collection before it closes the peer.
IO.select([peer])
peer.readpartial(4096)
before = GC.count
GC.start
p GC.count > before
p t.alive?

peer.close
puts t.value
cli.close
srv.close
