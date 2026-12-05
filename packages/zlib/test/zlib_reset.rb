# Zlib::Deflate#reset and Zlib::Inflate#reset start the stream over, dropping
# what was not handed over, and raise Zlib::Error on a closed stream
require "zlib"
d = Zlib::Deflate.new(Zlib::DEFAULT_COMPRESSION, -15)
a = d.deflate("hello hello hello", Zlib::FULL_FLUSH)
p a.empty?
p d.reset
p d.total_in, d.finished?
b = d.deflate("hello hello hello", Zlib::FULL_FLUSH)
p a == b
p Zlib::Inflate.new(-15).inflate(a + d.finish)
p d.finished?
p d.reset
p d.finished?
z = Zlib::Deflate.new
z << "abc"
p z.reset
p z.finish == Zlib::Deflate.deflate("")
g = Zlib::Deflate.new(9, 31)
g << "xyz"
g.reset
s = g.finish
p Zlib.gunzip(s)

i = Zlib::Inflate.new(-15)
p i.inflate(a)
p i.total_in == a.bytesize
p i.reset
p i.total_in, i.finished?
p i.inflate(a)
full = Zlib.deflate("abc" * 10)
j = Zlib::Inflate.new
p j.inflate(full)
p j.finished?
p j.reset
p j.finished?
p j.inflate(full[0, 5])
p j.reset
p j.inflate(full)
j.close
begin; j.reset; rescue Zlib::Error => e; p e.class, e.message; end
d.close
begin; d.reset; rescue Zlib::Error => e; p e.class, e.message; end
