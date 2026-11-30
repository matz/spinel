# Zlib::Inflate.inflate, Zlib.gunzip and GzipReader#read read the checksum
# right after the stream and ignore bytes that follow it; a wrong Adler-32
# is "incorrect data check".
require "zlib"
require "stringio"
z = Zlib::Deflate.deflate("ab")
p Zlib::Inflate.inflate(z)
p Zlib::Inflate.inflate(z + "junk")
p Zlib::Inflate.inflate(z + "\0")
p Zlib.gunzip(Zlib.gzip("ab") + "junk")
p Zlib::GzipReader.new(StringIO.new(Zlib.gzip("ab") + "junk")).read
bad = [120, 156, 75, 76, 2, 0, 1, 39, 0, 196].pack("C*")
begin
  Zlib::Inflate.inflate(bad)
rescue Zlib::DataError => e
  p e.message
end
big = "hello world " * 500
p Zlib::Inflate.inflate(Zlib::Deflate.deflate(big) + "xx").size
p Zlib.gunzip(Zlib.gzip(big)).size
