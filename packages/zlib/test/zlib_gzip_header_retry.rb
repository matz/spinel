# spinel: not-cruby
# GzipWriter's header counts as written only once the IO took it: a write
# the IO refuses leaves it to go out with the next one, so the member still
# starts with it; the input of the refused write was in the encoder, so it
# comes out too. (CRuby marks the header written before the IO takes it,
# and its member then has none, which is why this is not a CRuby program.)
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
