# spinel: int64
# ZStream: set_dictionary both ways, params mid-stream, adler, crc_table,
# checksum start range, incompressible input stored (zlib's 16383-byte
# blocks), read(0) at the end of a gzip member.
require "zlib"
r = Random.new(0)
rnd = r.bytes(20000)
z = Zlib::Deflate.deflate(rnd)
p z.bytesize, Zlib::Inflate.inflate(z) == rnd
mixed = ("abc" * 3000) + r.bytes(40000) + ("xyz" * 5000)
z = Zlib.deflate(mixed)
p z.bytesize < mixed.bytesize, Zlib.inflate(z) == mixed
g = Zlib.gzip(rnd)
p Zlib.gunzip(g) == rnd
d = Zlib::Deflate.new
out = d.deflate(r.bytes(5000), Zlib::SYNC_FLUSH) + d.deflate("hello" * 100, Zlib::SYNC_FLUSH) + d.finish
p Zlib.inflate(out).bytesize
d = Zlib::Deflate.new(Zlib::NO_COMPRESSION)
d << "abcdefghijk"
d.params(Zlib::BEST_COMPRESSION, Zlib::DEFAULT_STRATEGY)
d << "lm" * 50
p Zlib::Inflate.inflate(d.finish)
d = Zlib::Deflate.new
d.set_dictionary("hello world ")
d << "hello world again"
s = d.finish
i = Zlib::Inflate.new
begin
  i << s
rescue Zlib::NeedDict
  i.set_dictionary("hello world ")
end
p i.finish, i.adler == Zlib.adler32("hello world again"), d.adler == i.adler
begin
  i2 = Zlib::Inflate.new
  i2 << s
rescue Zlib::NeedDict
  begin
    i2.set_dictionary("wrong")
  rescue Zlib::DataError => e
    p e.message
  end
end
p Zlib.crc_table.size, Zlib.crc_table[255]
begin; Zlib.crc32("a", 2**64); rescue RangeError; p :range; end
p Zlib.crc32("a", 2**64 - 1)
require "stringio"
gz = Zlib::GzipReader.new(StringIO.new(Zlib.gzip("abc")))
gz.read
p gz.read(0), gz.read, gz.read(1)
p Zlib::Deflate.new.avail_in, Zlib::Deflate.new.data_type == Zlib::UNKNOWN
c = []
p Zlib::Deflate.deflate("a" * 1000) { |x| c << x }, Zlib.inflate(c.join)
c = []
p Zlib::Inflate.inflate(Zlib.deflate("hi")) { |x| c << x }, c
