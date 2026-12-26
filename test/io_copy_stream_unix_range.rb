# IO.copy_stream of a file range to a UNIX socket with a slow reader
require "socket"
require "tmpdir"

Dir.mktmpdir do |dir|
  path = File.join(dir, "f")
  data = (0..255).to_a.pack("C*") * 16384
  File.binwrite(path, data)
  sock, peer = UNIXSocket.pair
  r = Thread.new do
    got = +"".b
    while (c = peer.read(32768))
      got << c
      sleep 0.001
    end
    got
  end
  File.open(path, "rb") { |f| p IO.copy_stream(f, sock, data.bytesize - 3, 3), f.pos }
  sock.close
  p r.value == data.byteslice(3, data.bytesize - 3)
  peer.close
end

# a reader that has closed, and one that closes mid-copy: the copy raises and
# trap("PIPE") runs (macOS says ENOTCONN, with no signal; Linux may answer a
# reset where bytes were left unread)
mac = !!(RUBY_PLATFORM =~ /darwin/)
piped = false
trap("PIPE") { piped = true }
Dir.mktmpdir do |dir|
  path = File.join(dir, "f")
  File.binwrite(path, "y" * (16 << 20))
  [false, true].each do |midway|
    piped = false
    sock, peer = UNIXSocket.pair
    r = Thread.new { peer.read(10) if midway; peer.close }
    r.join unless midway
    begin
      File.open(path, "rb") { |f| IO.copy_stream(f, sock, 16 << 20, 0) }
      puts "no error"
    rescue Errno::EPIPE, Errno::ENOTCONN, Errno::ECONNRESET => e
      r.join
      sleep 0.05
      p mac || e.class == Errno::ECONNRESET || (piped && e.class == Errno::EPIPE)
    end
    sock.close
  end
end
