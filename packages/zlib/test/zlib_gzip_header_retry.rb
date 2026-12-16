# spinel: not-cruby
# GzipWriter's output leaves it only once the IO took it: a write the IO
# refuses keeps its bytes (the header with the first), and the next call
# writes them ahead of its own, so the member stays whole. A refused finish
# is finished again without a second footer, and a finish whose write was
# taken but whose IO flush failed only flushes when tried again. (CRuby
# drops a refused batch: its member then has no header, a hole or two
# footers, which is why this is not a CRuby program.)
require "zlib"

class RefusingIO
  attr_reader :data

  def initialize(refusals)
    @data = "".b
    @refusals = refusals
  end

  def write(s)
    if @refusals > 0
      @refusals -= 1
      raise IOError, "refused"
    end
    @data << s
    s.bytesize
  end
end

io = RefusingIO.new(1)
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
begin
  gz.write("refused, then ")
rescue IOError => e
  p e.message
end
gz.write("taken")
gz.finish
p io.data.byteslice(0, 3).bytes, Zlib.gunzip(io.data)

io = RefusingIO.new(1)
gz = Zlib::GzipWriter.new(io)
begin
  gz.flush
rescue IOError => e
  p e.message
end
gz.write("after a refused flush")
gz.finish
p Zlib.gunzip(io.data)

# Output the IO refused stays with the writer and goes out first next time:
# a refused sync write, and a refused finish, still give a whole member.
class FlakyIO
  attr_reader :data, :flushes

  def initialize(refuse_writes, refuse_flushes = 0)
    @data = "".b
    @refuse_writes = refuse_writes
    @refuse_flushes = refuse_flushes
    @flushes = 0
  end

  def write(s)
    if @refuse_writes.include?(@calls = (@calls || 0) + 1)
      raise IOError, "refused write #{@calls}"
    end
    @data << s
    s.bytesize
  end

  def flush
    @flushes += 1
    if @refuse_flushes > 0
      @refuse_flushes -= 1
      raise IOError, "refused flush"
    end
    self
  end
end

io = FlakyIO.new([2])
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
gz.sync = true
gz.write("one ")
begin
  gz.write("two ")
rescue IOError => e
  p e.message
end
gz.write("three")
begin
  gz.finish
rescue IOError => e
  p e.message
end
p Zlib.gunzip(io.data)

io = FlakyIO.new([2])
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
gz.write("body")
begin
  gz.finish
rescue IOError => e
  p e.message
end
gz.finish
p Zlib.gunzip(io.data), io.data.bytesize

# the last write taken, its IO flush refused: finish again adds nothing
io = FlakyIO.new([], 1)
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
gz.write("synced")
gz.sync = true   # finish's write then flushes the IO
begin
  gz.finish
rescue IOError => e
  p e.message
end
size = io.data.bytesize
gz.finish
p Zlib.gunzip(io.data), io.data.bytesize == size, io.flushes

# a flush owed while sync was on stays owed after sync is turned off
io = FlakyIO.new([], 1)
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
gz.sync = true
begin
  gz.write("abc")
rescue IOError => e
  p e.message
end
gz.sync = false
gz.finish
p Zlib.gunzip(io.data), io.flushes

# an owed flush is done before the next write takes its input: when it
# fails again the write has taken nothing, so retrying it adds it once
io = FlakyIO.new([], 2)
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
gz.sync = true
begin
  gz.write("abc")
rescue IOError => e
  p e.message
end
begin
  gz.write("def")
rescue IOError => e
  p e.message
end
gz.write("def")
gz.finish
p Zlib.gunzip(io.data), io.flushes

# with sync off, an explicit flush is the owed flush too: the IO is
# flushed once
io = FlakyIO.new([], 1)
gz = Zlib::GzipWriter.new(io)
gz.mtime = 1
gz.sync = true
begin
  gz.write("abc")
rescue IOError => e
  p e.message
end
gz.sync = false
gz.flush(Zlib::FULL_FLUSH)
p io.flushes
gz.finish
p Zlib.gunzip(io.data)

# a flush mode whose to_int answers a BasicObject is a TypeError
class FlushBlank
  def to_int
    BasicObject.new
  end
end
p((Zlib::Deflate.new.deflate("a", FlushBlank.new) rescue [$!.class, $!.message]))
