# File ranges to a socket that take several sends: a range longer than one
# send, a file shorter than the length, an offset past the end, and a peer
# that closes early.
require "socket"
require "tmpdir"

def pair
  server = TCPServer.new("127.0.0.1", 0)
  peer = TCPSocket.new("127.0.0.1", server.addr[1])
  socket = server.accept
  server.close
  [socket, peer]
end

Dir.mktmpdir do |dir|
  path = File.join(dir, "asset")
  data = (0..255).to_a.pack("C*") * 36864
  File.binwrite(path, data)

  socket, peer = pair
  reader = Thread.new do
    sleep 0.05
    peer.read
  end
  File.open(path, "rb") do |src|
    p IO.copy_stream(src, socket, data.bytesize, 3)
    p IO.copy_stream(src, socket, data.bytesize, data.bytesize - 10)
    p IO.copy_stream(src, socket, 100, data.bytesize)
    p IO.copy_stream(src, socket, 100, data.bytesize + 100)
    p src.pos
  end
  socket.close
  p reader.value == data.byteslice(3..) + data.byteslice(-10, 10)
  peer.close

  socket, peer = pair
  reader = Thread.new do
    peer.read(10)
    peer.close
  end
  begin
    File.open(path, "rb") { |src| IO.copy_stream(src, socket, data.bytesize, 0) }
    puts "no error"
  rescue SystemCallError
    puts "raised"
  end
  reader.join
  socket.close
end
