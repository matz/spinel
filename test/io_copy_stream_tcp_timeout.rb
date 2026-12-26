# spinel: not-cruby -- CRuby's copy_stream does not look at IO#timeout
# IO.copy_stream of a file range to a socket keeps the socket's IO#timeout.
require "socket"
require "tmpdir"

def pair
  server = TCPServer.new("127.0.0.1", 0)
  peer = TCPSocket.new("127.0.0.1", server.addr[1])
  sock = server.accept
  server.close
  [sock, peer]
end

Dir.mktmpdir do |dir|
  big = File.join(dir, "big")
  File.binwrite(big, "y" * (24 << 20))

  # a timeout that is no time interval raises before a byte goes out
  sock, peer = pair
  sock.timeout = false
  r = Thread.new { peer.read.bytesize }
  begin
    File.open(big, "rb") { |f| IO.copy_stream(f, sock, 100, 0) }
  rescue TypeError => e
    puts e.class
  end
  # ... but not where there is nothing to send
  File.open(big, "rb") do |f|
    p IO.copy_stream(f, sock, 100, f.size), IO.copy_stream(f, sock, 100, f.size + 1)
  end
  sock.close
  p r.value

  # a reader that makes progress for longer than the timeout
  sock, peer = pair
  sock.timeout = 2.0
  r = Thread.new do
    got = 0
    while (s = peer.read(1 << 20))
      got += s.bytesize
      sleep 0.12
    end
    got
  end
  File.open(big, "rb") { |f| p IO.copy_stream(f, sock, 24 << 20, 0), f.pos }
  sock.close
  p r.value

  # a reader that never reads
  sock, peer = pair
  sock.timeout = 0.3
  File.open(big, "rb") do |f|
    begin
      IO.copy_stream(f, sock, 24 << 20, 0)
    rescue IO::TimeoutError => e
      p e.class, f.pos
    end
  end
  sock.close
  peer.close
end
