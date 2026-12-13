# spinel: int64
# One-shot deflate is zlib's own, byte for byte: the size and CRC-32 of
# Zlib::Deflate.deflate at every level match what CRuby (linking libz)
# writes, for inputs that reach the lazy matcher, the window slide, the
# 16383-symbol block limit, stored blocks and dynamic trees. The inputs
# come from a small LCG, so they are the same here and in CRuby.
require "zlib"

seed = 12345
rnd = lambda do |n|
  seed = (seed * 1103515245 + 12345) & 0x7fffffff
  (seed >> 16) % n   # the high bits: an LCG's low bits repeat
end
bytes = lambda do |n|
  a = []
  n.times { a << rnd.call(256) }
  a.pack("C*")
end
words = %w[deflate inflate window match lazy block tree huffman stored length distance]
text = +""
text << words[rnd.call(words.size)] << (rnd.call(9) == 0 ? "\n" : " ") while text.bytesize < 120_000
mixed = +"".b
40.times do |i|
  mixed << text.byteslice(rnd.call(100_000), 2000).b << bytes.call(300) << ("z" * (i * 37)).b
end

inputs = {
  "empty" => "",
  "zeros10" => "\0" * 10,
  "zeros32k" => "\0" * 32 * 1024,
  "dots" => "." * 300_000,
  "random" => bytes.call(40_000),
  "text" => text,
  "mixed" => mixed,
}
inputs.each do |name, data|
  row = [name]
  [1, 2, 3, 4, 5, 6, 7, 8, 9].each do |lv|
    z = Zlib::Deflate.deflate(data, lv)
    raise "round trip #{name} #{lv}" unless Zlib::Inflate.inflate(z) == data
    row << "#{lv}:#{z.bytesize}/#{Zlib.crc32(z)}"
  end
  puts row.join(" ")
end
p Zlib.deflate("\0" * 10)
p Zlib::Deflate.deflate("abc", 1), Zlib::Deflate.deflate("abc", 9)
p Zlib.deflate(inputs["text"], 9, ).bytesize < Zlib.deflate(inputs["text"], 1).bytesize
z = Zlib::Deflate.new(6, -9)
p Zlib::Inflate.new(-9).inflate(z.deflate(text, Zlib::FINISH)) == text
# gzip headers: Zlib.gzip's is CRuby's (mtime now, XFL by level), a gzip
# Deflate's is libz's (no mtime, XFL 4 below level 2); the bodies match.
[0, 1, 6, 9].each do |lv|
  g = Zlib.gzip(text, level: lv)
  t = g.byteslice(4, 4).unpack1("V")
  d = Zlib::Deflate.new(lv, 31).deflate(text, Zlib::FINISH)
  # (level 0's stored blocks are sized by CRuby's output buffer in libz:
  # its headers are compared, not its bodies)
  body = lv == 0 ? [] : [Zlib.crc32(g.byteslice(10, g.bytesize - 10)), Zlib.crc32(d)]
  p [lv, g.bytes[0, 4], g.bytes[8, 2], (t - Time.now.to_i).abs < 60, d.bytes[0, 10]] + body
end
p Zlib.gunzip(Zlib.gzip(mixed, level: nil)) == mixed
[-32, -16, -15, -9, -8, 8, 9, 15, 16, 24, 25, 31, 32].each do |wb|
  begin
    Zlib::Deflate.new(6, wb)
    p [wb, :ok]
  rescue Zlib::StreamError => e
    p [wb, e.message]
  end
end
p Zlib::Deflate.new(6, 9).deflate(text, Zlib::FINISH).byteslice(0, 2).bytes
