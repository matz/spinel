# data_type is libz's: Deflate's guess from the first block it writes
# (TEXT, or BINARY when a control byte is in it; UNKNOWN until then and at
# level 0), Inflate's 0 before the stream and 64 once it has ended. A
# closed stream refuses it, as CRuby's does. Inflate's right after #reset is
# not asked: zlib 1.4 answers 0 there, older libz the 64 from before.
require "zlib"
r = []
d = Zlib::Deflate.new
r << d.data_type
d << "hello text " * 2000
r << d.data_type
d.flush
r << d.data_type
d << "\x00\x01" * 100
d.finish
r << d.data_type
d.reset
r << d.data_type
d.deflate("\x00\x01\x02" * 50, Zlib::FINISH)
r << d.data_type
[0, 1, 9].each do |lv|
  e = Zlib::Deflate.new(lv)
  e.deflate("tab\there\r\n" * 300, Zlib::SYNC_FLUSH)
  r << e.data_type
  f = e.dup
  r << f.data_type
end
e = Zlib::Deflate.new
e.deflate("", Zlib::FINISH)
r << e.data_type
e = Zlib::Deflate.new
e.deflate("\e[0m\a\b\f\v\x1a" * 40, Zlib::FINISH)
r << e.data_type
e = Zlib::Deflate.new(1)
e << "x" * 10
e.params(0, 0)
r << e.data_type
p r
t = "hello text " * 3000
[Zlib::Deflate.deflate(t), Zlib.deflate(t, 0), Zlib.gzip(t)].each_with_index do |z, k|
  i = Zlib::Inflate.new(k == 2 ? 31 : 15)
  r = [i.data_type]
  i << z
  r << i.data_type << i.finished?
  i.finish
  r << i.data_type
  i.reset
  i << z
  i.finish
  r << i.data_type
  p r
end
i = Zlib::Inflate.new
i.inflate(Zlib.deflate("abc") + "junk")
p [i.data_type, i.finished?]
[Zlib::Deflate.new, Zlib::Inflate.new].each do |z|
  z.close
  begin
    z.data_type
  rescue Zlib::Error => e
    p [z.class, e.class, e.message]
  end
end
