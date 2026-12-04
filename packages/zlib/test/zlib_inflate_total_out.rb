# Zlib::Inflate#total_out: the bytes inflated so far, whether the caller has
# taken them or not, and Zlib::Error once the stream is closed
require "zlib"
z = Zlib.deflate("abc" * 100)
i = Zlib::Inflate.new
p i.total_out
p i.inflate(z[0, 6]).bytesize, i.total_out
p i.inflate(z[6..]).bytesize, i.total_out
p i.finish.bytesize, i.total_out, i.total_in == z.bytesize
g = Zlib::Inflate.new(31)
g << Zlib.gzip("hello" * 9)
p g.total_out
r = Zlib::Inflate.new(-15)
r << Zlib::Deflate.new(Zlib::DEFAULT_COMPRESSION, -15).deflate("x" * 40000, Zlib::FINISH)
p r.total_out
r.close
p((r.total_out rescue $!.class))
