require "tmpdir"

Dir.mktmpdir do |dir|
  path = File.join(dir, "src")
  File.binwrite(path, "0123456789")
  File.open(path, "rb") do |src|
    src.read(2)
    reader, writer = IO.pipe
    begin
      p IO.copy_stream(src, writer, 3, 5)
      p reader.read(3)
      p src.pos
      p IO.copy_stream(src, writer, 2, nil)
      p reader.read(2)
      p src.pos
      p IO.copy_stream(src, writer, 100, 9)
      p reader.read(1)
      p src.read(1)
      p IO.copy_stream(src, writer, nil, 10)
      begin
        IO.copy_stream(reader, writer, 1, 0)
      rescue Errno::ESPIPE => e
        p e.class
      end
    ensure
      writer.close
      reader.close
    end
  end
end

# bytes still in the source's write buffer
require "stringio"

Dir.mktmpdir do |dir|
  path = File.join(dir, "buffered")
  File.open(path, "w+b") do |f|
    f.write("abc")
    s = StringIO.new
    p IO.copy_stream(f, s, 3, 0), s.string, f.pos
    f.write("d")
    p f.pread(4, 0)
    f.write("e")
    s = StringIO.new
    p IO.copy_stream(f, s, nil, 1), s.string, f.pos
    s = StringIO.new
    p IO.copy_stream(f, s, 0, 0), s.string, f.pos
  end
  File.open(path, "a+b") do |f|
    f.write("fg")
    p f.pread(2, f.size - 2)
  end
  File.open(path, "w+b") do |f|
    f.sync = true
    f.write("abc")
    s = StringIO.new
    p IO.copy_stream(f, s, 3, 0), s.string, f.pos
  end
  File.binwrite(path, "012345")
  File.open(path, "r+b") do |f|
    f.write("AB")
    s = StringIO.new
    p IO.copy_stream(f, s, 4, 0), s.string, f.pos
    f.write("C")
    s = StringIO.new
    p IO.copy_stream(f, s, 2), s.string, f.pos
  end
  ["r+b", "rb"].each do |mode|
    File.binwrite(path, "012345")
    File.open(path, mode) do |f|
      p f.read(2)
      s = StringIO.new
      p IO.copy_stream(f, s, 3, 0), s.string, f.pos
      p f.read(2)
    end
  end
  File.open(path, "w+b") do |f|
    f.write("abc")
    p IO.copy_stream(f, f, 6, 0), f.pos
    f.flush
    p File.binread(path)
  end
  reader, writer = IO.pipe
  s = StringIO.new
  begin
    IO.copy_stream(reader, s, 1, 0)
  rescue Errno::ESPIPE => e
    p e.class
  end
  reader.close
  writer.close
end

# the source's position after a copy with no offset
require "stringio"

Dir.mktmpdir do |dir|
  path = File.join(dir, "pos")
  File.open(path, "w+b") do |f|
    f.write("0123456789")
    f.rewind
    s = StringIO.new
    p IO.copy_stream(f, s, 4), s.string, f.pos
    f.seek(1, IO::SEEK_CUR)
    p f.pos, f.read(2)
    f.rewind
    IO.copy_stream(f, StringIO.new, 4, nil)
    f.seek(0, IO::SEEK_CUR)
    f.write("XY")
    f.rewind
    p f.read
  end
  ["rb", "r+b"].each do |mode|
    File.binwrite(path, "0123456789")
    File.open(path, mode) do |f|
      f.seek(2)
      s = StringIO.new
      p IO.copy_stream(f, s, 4), s.string, f.pos
      p f.read(2), f.pos
      f.rewind
      p f.read(2)
      s = StringIO.new
      p IO.copy_stream(f, s, nil), s.string, f.pos, f.read
    end
  end
end

# a write after a read and a seek, then a positional read
Dir.mktmpdir do |dir|
  path = File.join(dir, "mixed")
  File.binwrite(path, "0123456789")
  File.open(path, "r+b") do |f|
    f.read(3)
    f.seek(3)
    f.write("AB")
    p f.pread(4, 1)
    f.write("C")
    s = StringIO.new
    p IO.copy_stream(f, s, 4, 3), s.string, f.pos
  end
end

# the destination's pending output
Dir.mktmpdir do |dir|
  path = File.join(dir, "dst")
  File.open(path, "wb") do |f|
    f.write("GHIJ")
    p IO.copy_stream(path, f, 4)
    p IO.copy_stream(path, f, 4, 2), f.pos
    File.open(path, "rb") do |g|
      f.write("kl")
      p IO.copy_stream(g, f, 3, 12)
    end
  end
  p File.binread(path)
end

# a source that cannot be read leaves the destination alone
Dir.mktmpdir do |dir|
  path = File.join(dir, "src")
  keep = File.join(dir, "keep")
  File.binwrite(path, "abc")
  File.binwrite(keep, "old")
  closed = File.open(path, "rb")
  closed.close
  writer = File.open(File.join(dir, "w"), "wb")
  [closed, writer].each do |src|
    begin
      IO.copy_stream(src, keep, 1)
    rescue IOError => e
      p e.message
    end
    begin
      IO.copy_stream(src, keep, 1, 0)
    rescue IOError => e
      p e.message
    end
    begin
      IO.copy_stream(src, keep, nil)
    rescue IOError => e
      p e.message
    end
    p File.binread(keep)
  end
  writer.close
end

# a shared descriptor: nothing past what was read is consumed
Dir.mktmpdir do |dir|
  path = File.join(dir, "shared")
  File.binwrite(path, "l1\nl2\nl3\n")
  File.open(path) do |f|
    p f.sysread(3)
    g = IO.for_fd(f.fileno, autoclose: false)
    p g.sysread(3), f.sysread(3)
  end
  File.open(path) do |f|
    p f.readpartial(3)
    $stdout.flush
    Process.wait(fork { p f.readpartial(3); $stdout.flush; exit!(0) })
    p f.readpartial(20)
  end
  File.open(path) do |f|
    p f.readpartial(3)
    $stdout.flush
    system("cat", in: f)
    IO.popen(["cat"], in: f) { |c| p c.read }
    f.rewind
    g = f.dup
    p g.sysread(3), f.sysread(3)
    g.close
  end
  require "stringio"
  File.open(path, "rb") do |f|
    s = StringIO.new
    p IO.copy_stream(f, s, 3), s.string
    $stdout.flush
    system("cat", in: f)
  end
end

# a change made through another handle is read
Dir.mktmpdir do |dir|
  path = File.join(dir, "other")
  File.binwrite(path, "0123456789")
  File.open(path) do |f|
    p f.sysread(2)
    File.open(path, "r+b") { |g| g.pwrite("ABCD", 2) }
    p f.sysread(4)
    File.open(path, "r+b") { |g| g.truncate(7) }
    p f.sysread(9)
  end
  File.binwrite(path, "0001")
  File.open(path, "r+") do |f|
    File.open(path, "r+") do |g|
      p f.sysread(4)
      g.syswrite("0002")
      f.sysseek(0)
      p f.sysread(4)
      g.sysseek(0)
      g.syswrite("0003")
      f.sysseek(0)
      p f.readpartial(4)
    end
  end
  File.binwrite(path, "0123456789")
  File.open(path, "r+") do |f|
    p f.sysread(4)
    p f.sysseek(0, IO::SEEK_CUR)
    p f.sysseek(1, IO::SEEK_CUR)
    p f.sysread(2)
    p f.readpartial(1), f.sysseek(2), f.readpartial(2)
  end
end

# pushed-back bytes come alone, and a write follows a partial read
Dir.mktmpdir do |dir|
  path = File.join(dir, "back")
  File.binwrite(path, "0123456789")
  File.open(path) do |f|
    f.ungetc("Q")
    p f.readpartial(4), f.readpartial(4)
  end
  File.open(path) do |f|
    f.gets("3")
    p f.readpartial(20)
  end
  File.open(path, "r+b") do |f|
    p f.readpartial(4)
    f.write("XY")
  end
  p File.binread(path)
  File.binwrite(path, "0123456789")
  File.open(path, "r+b") do |f|
    p f.sysread(4)
    f.syswrite("XY")
    p f.sysread(2)
  end
  p File.binread(path)
  File.binwrite(path, "0123456789")
  require "stringio"
  File.open(path, "r+b") do |f|
    p IO.copy_stream(f, StringIO.new, 4)
    f.write("XY")
  end
  p File.binread(path)
end

# a destination that cannot take the bytes
Dir.mktmpdir do |dir|
  path = File.join(dir, "src")
  File.binwrite(path, "abc")
  # (where there is no /dev/full, the line it would print)
  if File.exist?("/dev/full")
    begin
      p IO.copy_stream(path, "/dev/full", 3)
    rescue Errno::ENOSPC => e
      p e.class
    end
  else
    p Errno::ENOSPC
  end
  # a File destination behind its own buffered bytes
  File.open(File.join(dir, "out"), "w+b") do |f|
    f.write("x")
    p IO.copy_stream(path, f, 3), f.pos
    f.write("y")
    f.rewind
    p f.read
  end
end

# a pushed-back byte that differs from the one read keeps the rest readable
require "stringio"
Dir.mktmpdir do |dir|
  path = File.join(dir, "ungetc")
  File.binwrite(path, "0123456789")
  copy = lambda do |f, len|
    s = StringIO.new
    p IO.copy_stream(f, s, len), s.string, f.pos, f.read
  end
  File.open(path) do |f|
    f.getc
    f.ungetc("Q")
    copy.call(f, 4)
  end
  File.open(path) do |f|
    f.read(2)
    f.ungetc("QR")
    copy.call(f, 4)
  end
  File.open(path) do |f|
    f.getbyte
    f.ungetbyte(65)
    copy.call(f, nil)
  end
  File.open(path) do |f|
    f.gets("3")
    f.ungetc("x")
    copy.call(f, 3)
  end
  File.open(path, "r+b") do |f|
    f.getc
    f.ungetc("Q")
    copy.call(f, 4)
  end
end

# output buffered before a full non-blocking pipe is waited for, not dropped
require "io/nonblock"
require "stringio"
Dir.mktmpdir do |dir|
  path = File.join(dir, "fifo")
  File.mkfifo(path)
  src = File.join(dir, "src")
  File.binwrite(src, "abc")
  reader = File.open(path, File::RDONLY | File::NONBLOCK)
  f = File.open(path, "wb")
  g = File.open(path, "wb")
  [4096, 1].each do |size|
    loop do
      g.write_nonblock("x" * size)
    rescue IO::WaitWritable
      break
    end
  end
  f.write("GHIJKL")
  f.nonblock = true
  drain = Thread.new do
    sleep 0.05
    reader.nonblock = false
    reader.read
  end
  p IO.copy_stream(src, f, 3)
  f.write("m")
  p IO.copy_stream(src, f, 0)
  f.close
  g.close
  p drain.value[-10..]
  reader.close
end

# a destination that was read from is written where it stands
Dir.mktmpdir do |dir|
  src = File.join(dir, "src")
  File.binwrite(src, "abc")
  path = File.join(dir, "rw")
  File.binwrite(path, "0123456789")
  File.open(path, "r+b") do |f|
    p f.read(2)
    p IO.copy_stream(src, f, 3), f.pos, f.read(2)
    f.rewind
    p f.read
  end
end

# threads that copy from one File get each record once: every length is a
# whole number of the 8-byte records, so no read splits one
def records(chunks) = chunks.join.scan(/.{8}/m).sort

Dir.mktmpdir do |dir|
  src = File.join(dir, "src")
  want = (0...5000).map { |i| "%07d\n" % i }
  File.binwrite(src, want.join)
  [8, 64, 9000].each do |length|
    f = File.open(src)
    threads = 4.times.map do
      Thread.new do
        got = []
        loop do
          out = StringIO.new
          break if IO.copy_stream(f, out, length) == 0
          got << out.string
        end
        got
      end
    end
    p records(threads.flat_map(&:value)) == want
    f.close
  end
end

# a FIFO destination waits off the worker, and an interrupted copy leaves no use
Dir.mktmpdir do |dir|
  path = File.join(dir, "fifo")
  File.mkfifo(path)
  big = "x" * 1_000_000
  reader = Thread.new { File.open(path, "rb") { |r| r.read.bytesize } }
  File.open(path, "wb") { |w| p IO.copy_stream(StringIO.new(big), w, 1_000_000) }
  p reader.value
  # a reader whose first read is small leaves the FIFO with room for less than a chunk
  reader = Thread.new do
    File.open(path, "rb") do |r|
      n = r.readpartial(9).bytesize
      loop { n += r.readpartial(65536).bytesize }
    rescue EOFError
      n
    end
  end
  File.open(path, "wb") { |w| p IO.copy_stream(StringIO.new(big), w, 300_000) }
  p reader.value
  # lines of less than PIPE_BUF bytes from several Threads stay whole
  hold = File.open(path, "r+")
  got = +""
  reader = Thread.new { File.open(path, "rb") { |r| got << r.readpartial(4096) while got.bytesize < 454_500 } }
  writers = %w[a b c].map do |c|
    line = c * 100 + "\n"
    Thread.new { File.open(path, "wb") { |w| 1500.times { IO.copy_stream(StringIO.new(line), w, 101) } } }
  end
  writers.each(&:join)
  reader.join
  hold.close
  p got.split("\n").count { |line| line.bytesize != 100 || line.squeeze.size != 1 }
  # a reader that closes early ends the copy with EPIPE
  reader = Thread.new { File.open(path, "rb") { |r| r.readpartial(9); sleep 0.2 } }
  File.open(path, "wb") do |w|
    IO.copy_stream(StringIO.new(big), w, 900_000)
  rescue Errno::EPIPE
    puts "EPIPE"
  end
  reader.join
  trap("INT", "DEFAULT")   # a shell's & leaves it ignored
  g = File.open(path, "r+")
  killer = Thread.new { sleep 0.3; Process.kill(:INT, Process.pid) }
  begin
    IO.copy_stream(StringIO.new(big), g, 1_000_000)
  rescue Interrupt
    puts "interrupted"
  end
  killer.join
  g.reopen(File.open(File.join(dir, "after"), "w"))
  g.write("ok")
  g.close
  p File.read(File.join(dir, "after"))
end

# a copy and readpartial on other Threads share a File's position
Dir.mktmpdir do |dir|
  src = File.join(dir, "src")
  want = (0...25_000).map { |i| "%07d\n" % i }
  File.binwrite(src, want.join)
  5.times do
    f = File.open(src)
    copies = 2.times.map do
      Thread.new do
        got = []
        loop do
          out = StringIO.new
          break if IO.copy_stream(f, out, 8) == 0
          got << out.string
        end
        got
      end
    end
    reads = 2.times.map do
      Thread.new do
        got = []
        loop { got << f.readpartial(5000) }
      rescue EOFError
        got
      end
    end
    p records((copies + reads).flat_map(&:value)) == want
    f.close
  end
end

# a read, then a copy shorter than what stdio holds: the descriptor is left
# after the copy
require "stringio"
Dir.mktmpdir do |dir|
  path = File.join(dir, "held")
  ["rb", "r+"].each do |mode|
    File.binwrite(path, "0123456789")
    File.open(path, mode) do |f|
      p f.read(2)
      # (nothing asks the File between the copy and the sysread)
      p IO.copy_stream(f, StringIO.new, 3)
      p IO.for_fd(f.fileno, autoclose: false).sysread(4)
      p f.pos
    end
  end
  # (a byte pushed back and not copied is still read)
  File.binwrite(path, "0123456789")
  File.open(path, "rb") do |f|
    p f.read(2)
    f.ungetc("QR")
    o = StringIO.new
    p IO.copy_stream(f, o, 1), o.string, f.read(3)
  end
  # (one that differs from the file only far in)
  File.binwrite(path, "x" * 100)
  File.open(path, "rb") do |f|
    f.read(50)
    f.ungetc("x" * 20 + "Y")
    p IO.copy_stream(f, StringIO.new, 1), f.read(24)
  end
end
