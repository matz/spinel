# Truncated zlib and gzip streams raise instead of returning partial or
# unchecked output when the Adler-32 / CRC-32 trailer is cut short.
require "zlib"

z = Zlib::Deflate.deflate("hello world " * 20)
[1, 2, 3, 4, 5, z.bytesize - 1, z.bytesize].each do |cut|
  begin
    Zlib::Inflate.inflate(z.byteslice(0, z.bytesize - cut))
    p [:zlib_cut, cut, :unexpected]
  rescue Zlib::BufError => e
    p [:zlib_cut, cut, e.class, e.message]
  end
end

["", "\x78"].each do |short|
  begin
    Zlib.inflate(short)
    p [:short, short.bytesize, :unexpected]
  rescue Zlib::BufError => e
    p [:short, short.bytesize, e.class, e.message]
  end
end

begin
  Zlib.inflate("\x00\x00")
  p [:bad_method, :unexpected]
rescue Zlib::DataError => e
  p [:bad_method, e.class, e.message]
end

g = Zlib.gzip("hello world " * 20)
[1, 4, 8].each do |cut|
  begin
    Zlib.gunzip(g.byteslice(0, g.bytesize - cut))
    p [:gzip_cut, cut, :unexpected]
  rescue Zlib::Error => e
    p [:gzip_cut, cut, true]
  end
end

bad_isize = g.byteslice(0, g.bytesize - 4) + [999].pack("V")
begin
  Zlib.gunzip(bad_isize)
  p [:gzip_bad_isize, :unexpected]
rescue Zlib::Error => e
  p [:gzip_bad_isize, e.message]
end
