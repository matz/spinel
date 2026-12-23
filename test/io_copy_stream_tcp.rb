require "socket"
require "tmpdir"

Dir.mktmpdir do |dir|
  path = File.join(dir, "asset")
  data = (0..255).to_a.pack("C*") * 8192
  File.binwrite(path, data)
  server = TCPServer.new("127.0.0.1", 0)
  peer = TCPSocket.new("127.0.0.1", server.addr[1])
  socket = server.accept
  server.close
  reader = Thread.new do
    sleep 0.05
    peer.read
  end
  File.open(path, "rb") do |src|
    src.read(5)
    p IO.copy_stream(src, socket, 0, 2)
    p IO.copy_stream(src, socket, data.bytesize, 37)
    p IO.copy_stream(src, socket, 7, 1)
    p src.pos
    p IO.copy_stream(src, socket, 8)
    p src.pos
  end
  # another file: a queued sendfile can still refer to the pages of the first
  other = File.join(dir, "other")
  File.binwrite(other, data.byteslice(0, 256))
  File.open(other, "r+b") do |src|
    src.write("new")
    p IO.copy_stream(src, socket, 5, 0)
  end
  socket.close
  p reader.value == data.byteslice(37..) + data.byteslice(1, 7) + data.byteslice(5, 8) + "new".b + data.byteslice(3, 2)
  peer.close
end
