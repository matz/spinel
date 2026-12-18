# spinel: int64
# A Zlib::Deflate written in pieces is libz's, byte for byte, as one
# compressed in one call is (zlib_deflate_exact.rb): the encoder keeps its
# window, hash chains and pending symbols between calls, NO_FLUSH answers
# the blocks it completed, SYNC_FLUSH / FULL_FLUSH end with libz's empty
# stored block, #params and #set_dictionary act as deflateParams and
# deflateSetDictionary, and GzipWriter with sync on writes CRuby's bytes.
# Each line is the sizes and CRC-32s of what the calls answered, which
# CRuby (linking libz) writes the same. The inputs come from a small LCG.
require "zlib"
require "stringio"

seed = 7
rnd = lambda do |n|
  seed = (seed * 1103515245 + 12345) & 0xffffffff
  (seed >> 16) % n   # the high bits: an LCG's low bits repeat
end
words = %w[the quick brown fox jumps over lazy dog zlib deflate stream window block flush]
text = +""
text << words[rnd.call(words.size)] << " " while text.bytesize < 200_000
text = text.byteslice(0, 200_000)
noise = (0...30_000).map { rnd.call(256) }.pack("C*")
mixed = text.byteslice(0, 40_000).b + noise + text.byteslice(40_000, 60_000).b

sig = lambda do |outs|
  outs.map { |o| "#{o.bytesize}:#{Zlib.crc32(o).to_s(16)}" }.join(" ")
end
pieces = lambda do |data, sizes|
  out = []
  pos = 0
  i = 0
  while pos < data.bytesize
    out << data.byteslice(pos, sizes[i % sizes.size])
    pos += sizes[i % sizes.size]
    i += 1
  end
  out
end
total = lambda do |outs|
  c = 0
  outs.each { |o| c = Zlib.crc32(o, c) }
  "#{outs.size} calls #{outs.sum(&:bytesize)} bytes crc #{c.to_s(16)}"
end

# NO_FLUSH answers the header, then each block as it completes
d = Zlib::Deflate.new
p d.deflate("abc"), d.deflate("abc", Zlib::SYNC_FLUSH), d.flush(Zlib::FULL_FLUSH)
p d.finish

# each flush mode at a fast and a lazy level, the window kept across calls
{ "mixed" => mixed, "text" => text }.each do |name, data|
  [1, 6].each do |lv|
    [Zlib::NO_FLUSH, Zlib::SYNC_FLUSH, Zlib::FULL_FLUSH].each do |mode|
      d = Zlib::Deflate.new(lv)
      outs = pieces.call(data, [7, 3000, 20_000]).map { |c| d.deflate(c, mode) }
      outs << d.finish
      puts "#{name} L#{lv} mode #{mode}: #{total.call(outs)}"
      raise "round trip" unless Zlib.inflate(outs.join) == data.b
    end
  end
end

# the empty block at a flush that fills CRuby's first 1024-byte buffer
# comes out twice, as libz writes it again on the next call
[[4244, 1], [5113, 6], [5124, 6]].each do |n, lv|
  [Zlib::SYNC_FLUSH, Zlib::FULL_FLUSH].each do |mode|
    d = Zlib::Deflate.new(lv)
    out = d.deflate(text.byteslice(0, n), mode)
    p [out.bytesize, out.byteslice(out.bytesize - 9, 9)]
  end
end

# << holds its output for the next call that answers
d = Zlib::Deflate.new
d << text.byteslice(0, 50_000) << text.byteslice(50_000, 9)
puts sig.call([d.flush, d.deflate(text.byteslice(60_000, 1000)), d.flush_next_out, d.finish])

# window sizes and wrappers
[9, 12, -10, -15, 31].each do |wb|
  d = Zlib::Deflate.new(6, wb)
  outs = pieces.call(text.byteslice(0, 80_000), [5000, 300]).each_with_index.map do |c, i|
    d.deflate(c, i.odd? ? Zlib::SYNC_FLUSH : Zlib::NO_FLUSH)
  end
  outs << d.finish
  puts "wbits #{wb}: #{total.call(outs)} adler #{d.adler}"
end

# params: a level within the same matcher swaps the configuration; one
# across matchers compresses what came before at the old level first
[[6, 9], [6, 2], [1, 9], [9, 1]].each do |a, b|
  d = Zlib::Deflate.new(a)
  d << text.byteslice(0, 30_000)
  d.params(b, Zlib::DEFAULT_STRATEGY)
  outs = [d.deflate(text.byteslice(30_000, 30_000)), d.finish]
  puts "params #{a}->#{b}: #{sig.call(outs)}"
end

# a dictionary is matched into: zlib before the first call, raw at a block
# boundary
dict = text.byteslice(1000, 3000)
[15, -15].each do |wb|
  d = Zlib::Deflate.new(6, wb)
  d.set_dictionary(dict)
  puts "dict #{wb}: #{sig.call([d.deflate(text.byteslice(0, 20_000), Zlib::FINISH)])}"
end
d = Zlib::Deflate.new(6, -15)
a = d.deflate(text.byteslice(0, 9000), Zlib::SYNC_FLUSH)
d.set_dictionary(dict)
puts "raw dict after sync: #{sig.call([a, d.deflate(text.byteslice(9000, 9000), Zlib::FINISH)])}"
d = Zlib::Deflate.new
d << "x"
begin
  d.set_dictionary(dict)
rescue Zlib::StreamError => e
  p e.class
end

# with a block, CRuby hands its buffer over in 16384-byte pieces as it
# fills and the rest when the stream ends
d = Zlib::Deflate.new
got = []
answers = pieces.call(mixed, [9000, 120]).each_with_index.map do |c, i|
  d.deflate(c, i % 3 == 0 ? Zlib::SYNC_FLUSH : Zlib::NO_FLUSH) { |o| got << o }
end
p answers.uniq, d.finish { |o| got << o }
puts "block: #{total.call(got)} #{got.map(&:bytesize).inspect}"

# a copy deflates on from where the original was
d = Zlib::Deflate.new
a = d.deflate(text.byteslice(0, 20_000), Zlib::SYNC_FLUSH)
b = d.deflate(text.byteslice(20_000, 777))
e = d.dup
puts "dup: #{sig.call([a, b, d.deflate(text.byteslice(30_000, 5000), Zlib::FINISH), e.deflate(text.byteslice(40_000, 5000), Zlib::FINISH)])}"

# GzipWriter: sync on deflates each write with SYNC_FLUSH
[true, false].each do |sync|
  io = StringIO.new(+"")
  gz = Zlib::GzipWriter.new(io, 6)
  gz.mtime = 1_000_000
  gz.orig_name = "x.txt"
  gz.sync = sync
  pieces.call(text.byteslice(0, 60_000), [700, 5000, 13]).each_with_index do |c, i|
    gz.write(c)
    gz.flush if !sync && i % 7 == 6
  end
  gz.finish
  puts "gzipwriter sync=#{sync}: #{sig.call([io.string])}"
  raise "round trip" unless Zlib.gunzip(io.string) == text.byteslice(0, 60_000)
end

# after #close every call but #closed? and #flush_next_out is refused, as
# CRuby's, and what the stream held is gone
d = Zlib::Deflate.new
d << "x" * 1000
d.close
[-> { d.deflate("x") }, -> { d << "x" }, -> { d.flush }, -> { d.finish }, -> { d.params(1, 0) },
 -> { d.set_dictionary("a") }, -> { d.adler }, -> { d.close }].each do |f|
  f.call
rescue Zlib::Error => e
  p [e.class, e.message]
end
p d.closed?, d.flush_next_out

# a block that breaks has taken its piece: it is not handed over again
d = Zlib::Deflate.new
got = []
d.deflate(mixed, Zlib::FINISH) { |c| got << c; break }
p got.map(&:bytesize), d.flush_next_out.byteslice(0, 16384) == got[0]

# #params answers only what fitted CRuby's buffer when its flush ended the
# block; libz keeps the rest pending and the next call hands it over. With
# no buffer (the last call handed it over) the flush is a StreamError.
[[6, 1], [1, 6]].each do |a, b|
  d = Zlib::Deflate.new(a)
  d << noise << text.byteslice(0, 30_000)
  d.params(b, Zlib::DEFAULT_STRATEGY)
  r1 = d.flush_next_out
  begin
    d.params(a, Zlib::DEFAULT_STRATEGY)
  rescue Zlib::StreamError => e
    p e.message
  end
  d << text.byteslice(0, 100)
  d.params(a, Zlib::DEFAULT_STRATEGY)
  d << noise.byteslice(0, 25_000)
  d.params(b, Zlib::DEFAULT_STRATEGY)
  outs = [r1, d.flush_next_out, d.deflate(text.byteslice(30_000, 5000)), d.finish]
  puts "params split #{a}->#{b}: #{sig.call(outs)}"
end

# PARTIAL_FLUSH (1) and BLOCK (5) are libz's flushes too; another mode is a
# StreamError that keeps its input for the next call
[1, 5, 6].each do |m|
  d = Zlib::Deflate.new(6, -15)
  a = (d.deflate("abcabc", m) rescue $!.class)
  b = (d.deflate("de", m) rescue $!.class)
  p [m, a, b, d.deflate("", Zlib::SYNC_FLUSH), d.finish]
end

# total_in and adler are libz's: what it has read (a dictionary included),
# the dictionary's checksum until the first call
d = Zlib::Deflate.new
d.set_dictionary("hello")
p [d.total_in, d.adler]
d.deflate("xyz")
p [d.total_in, d.adler]
d = Zlib::Deflate.new(6, 31)
d.deflate("xyz")
p [d.total_in, d.adler]

# a block that breaks at the first hand-over leaves the input libz had not
# read, and the output past the buffer, to the next call
d = Zlib::Deflate.new
d.deflate(noise * 10, Zlib::NO_FLUSH) { |c| break }
p [d.total_in, d.adler == Zlib.adler32((noise * 10).byteslice(0, d.total_in)), d.flush_next_out.bytesize]
rest = d.finish
p [rest.bytesize, d.total_in]

# a flush with output still owed is not a BufError; a #params that does not
# flush leaves the owed output where it is
d = Zlib::Deflate.new(1)
d << noise.byteslice(0, 2000)
d.params(6, Zlib::DEFAULT_STRATEGY)
d.params(6, Zlib::DEFAULT_STRATEGY)
p d.flush_next_out.bytesize
p d.flush(5).bytesize

# a flush mode is a C int, as CRuby takes it
d = Zlib::Deflate.new
[4294967296, -4294967296].each do |m|
  d.deflate("abc", m)
rescue RangeError => e
  p e.message
end

# finished? once the end is handed over, not when the last block begins
d = Zlib::Deflate.new
d.deflate(noise, Zlib::FINISH) { break }
p d.finished?
p d.finish.bytesize, d.finished?

# output #params owed that fills the block's buffer is handed over first;
# the call's input is not lost
[[30_000, 1, 6], [45_000, 6, 1]].each do |n, a, b|
  d = Zlib::Deflate.new(a)
  d << (noise * 2).byteslice(0, n)
  d.params(b, Zlib::DEFAULT_STRATEGY)
  got = []
  d.deflate("more input here " * 50) { |c| got << c }
  all = got.join + d.flush_next_out + d.finish
  p [got.map(&:bytesize), Zlib.inflate(all).bytesize]
end

# a flush mode converts as a C int: to_int, a Float truncated, nil for the
# method's default; a String is a TypeError
class FlushTwo
  def to_int
    2
  end
end
d = Zlib::Deflate.new
p d.deflate("abc", FlushTwo.new), d.deflate("de", nil), d.flush(nil), d.deflate("f", 2.7)
p((d.deflate("g", "2") rescue $!.class))
class FlushFloat
  def to_int
    2.7
  end
end
p((d.deflate("h", FlushFloat.new) rescue [$!.class, $!.message]))
