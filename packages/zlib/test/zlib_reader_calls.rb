# GzipReader checks the header when it is made, and answers #crc, #unused
# and .zcat.
require "zlib"
require "stringio"
def try
  p yield
rescue Zlib::Error, TypeError, ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
GZ = Zlib.gzip("line1\nline2\nline3")
def rd(s = GZ) = Zlib::GzipReader.new(StringIO.new(s))
def with(at, byte)
  s = GZ.dup
  s.setbyte(at, byte)
  s
end

try { rd("") }
try { rd("garbage data here") }
try { rd(GZ[0, 9]) }
[[1, 0], [2, 7], [3, 2], [3, 0x20], [3, 0x40], [3, 0xc0]].each { |at, b| try { rd(with(at, b)) } }
try { rd(with(3, 1)).read }
try { rd(with(3, 4)[0, 11]) }
try { rd(with(3, 8)[0, 14]) }
try { Zlib::GzipReader.new(nil) }
try { Zlib::GzipReader.open(nil) }
try { Zlib::GzipWriter.open(nil) }
out = StringIO.new(+"")
w = Zlib::GzipWriter.new(out)
w.orig_name = "name"
w.comment = "a comment"
w.write("body")
w.close
r = rd(out.string)
p r.orig_name, r.comment, r.read

r = rd
p r.crc
r.gets
p r.crc == Zlib.crc32("line1\n")
r.ungetc("abcdefghi")
p r.crc == Zlib.crc32("line1\n")
r.read(10)
p r.crc == Zlib.crc32("line1\nl")
r.rewind
p r.crc
r.read
p r.crc == Zlib.crc32("line1\nline2\nline3")
r.close
try { r.crc }
p r.unused

p rd.unused
r = rd
r.read
p r.unused
r = rd(GZ + "tail")
p r.unused, r.read(1), r.unused, r.read.size, r.unused, r.unused.encoding
r.ungetc("a")
p r.unused
io = StringIO.new(GZ + "tail")
r = Zlib::GzipReader.new(io)
r.each_line { |l| l }
io.pos -= r.unused.bytesize
p io.read

p Zlib::GzipReader.zcat(StringIO.new(GZ + Zlib.gzip("") + Zlib.gzip("\xff".b)))
p Zlib::GzipReader.zcat(StringIO.new(GZ)).encoding
lines = []
p Zlib::GzipReader.zcat(StringIO.new(GZ + GZ)) { |l| lines << l }
p lines
try { Zlib::GzipReader.zcat(StringIO.new(GZ + "junk")) }
try { Zlib::GzipReader.zcat(StringIO.new("")) }

try { rd.ungetc(nil) }
try { rd.ungetc(5.5) }
try { rd.ungetbyte(nil) }
r = rd
r.ungetc(65)
r.ungetbyte("xyz")
r.ungetbyte(321)
p r.read(4)
