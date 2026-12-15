# spinel: int64
# Level 0 is libz's too: its stored blocks are sized by the output space
# each deflate() call has, which is CRuby's buffer (1024 bytes, then grown
# by half its length, 2048 at least, up to 16384 a step), so the bytes
# follow that buffer: one-shot Zlib.deflate and Zlib.gzip, a Deflate in
# pieces with each flush, a block form, #params into and out of level 0
# (the hash slid or cleared after it), and GzipWriter. Each line is the
# sizes and a CRC-32 of what the calls answered, as CRuby (linking libz)
# writes them. The inputs come from a small LCG.
require "zlib"
require "stringio"

seed = 99
rnd = lambda do |n|
  seed = (seed * 1103515245 + 12345) & 0xffffffff
  (seed >> 16) % n   # the high bits: an LCG's low bits repeat
end
words = %w[alpha beta gamma delta stored block window flush]
text = +""
text << words[rnd.call(words.size)] << " " while text.bytesize < 150_000
noise = (0...150_000).map { rnd.call(256) }.pack("C*")
data = noise + text.b

sig = lambda do |outs|
  c = 0
  outs.each { |o| c = Zlib.crc32(o, c) }
  "#{outs.map(&:bytesize).inspect} crc #{c.to_s(16)}"
end
pieces = lambda do |s, sizes|
  out = []
  pos = 0
  i = 0
  while pos < s.bytesize
    out << s.byteslice(pos, sizes[i % sizes.size])
    pos += sizes[i % sizes.size]
    i += 1
  end
  out
end

# one call: blocks around the first buffers and the 32K window
[0, 5, 1018, 1019, 3072, 32768, 33000, 70_000, 300_000].each do |n|
  d = data.byteslice(0, n)
  puts "deflate #{n}: #{sig.call([Zlib.deflate(d, 0)])}"
  puts "gzip body #{n}: #{sig.call([Zlib.gzip(d, level: 0).byteslice(10, 1 << 30)])}"
  raise "round trip" unless Zlib.inflate(Zlib.deflate(d, 0)) == d
end

# in pieces, with each flush mode
[[7, 100, 4000], [33_000], [65_536, 10]].each do |sizes|
  [Zlib::NO_FLUSH, Zlib::SYNC_FLUSH, Zlib::FULL_FLUSH].each do |mode|
    d = Zlib::Deflate.new(0)
    outs = pieces.call(data, sizes).map { |c| d.deflate(c, mode) }
    outs << d.finish
    puts "#{sizes.inspect} mode #{mode}: #{sig.call(outs).split(" crc ").last} #{outs.sum(&:bytesize)}"
    raise "round trip" unless Zlib.inflate(outs.join) == data
  end
end

# the block form: the buffer handed over at 16384
d = Zlib::Deflate.new(0)
got = []
pieces.call(data, [9000, 120]).each_with_index do |c, i|
  d.deflate(c, i % 4 == 3 ? Zlib::SYNC_FLUSH : Zlib::NO_FLUSH) { |o| got << o }
end
d.finish { |o| got << o }
puts "block: #{got.size} pieces #{sig.call(got).split(" crc ").last}"

# params into and out of level 0
[[6, 0], [0, 6], [0, 1, 0], [9, 0, 9]].each do |levels|
  d = Zlib::Deflate.new(levels[0])
  outs = []
  li = 1
  pieces.call(data, [20_000, 33]).each_with_index do |c, i|
    d << c
    if i % 4 == 3 && li < levels.size
      d.params(levels[li], Zlib::DEFAULT_STRATEGY)
      li += 1
      outs << d.deflate("", Zlib::NO_FLUSH)
    end
  end
  outs << d.finish
  puts "params #{levels.inspect}: #{sig.call(outs)}"
  raise "round trip" unless Zlib.inflate(outs.join) == data
end

# GzipWriter at level 0, with sync and without
[true, false].each do |sync|
  io = StringIO.new(+"")
  gz = Zlib::GzipWriter.new(io, 0)
  gz.mtime = 77
  gz.sync = sync
  pieces.call(data, [700, 5000, 13]).each { |c| gz.write(c) }
  gz.finish
  puts "gzipwriter sync=#{sync}: #{sig.call([io.string])}"
end
