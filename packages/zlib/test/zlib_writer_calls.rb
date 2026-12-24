# GzipWriter takes what IO's writing methods take, and closing a gzip file
# answers its IO the first time and nil after.
require "zlib"
require "stringio"
class Pair
  def to_ary = [1, 2]
end
class Text
  def to_s = "obj"
end
class Sink
  def write(s) = s.bytesize
end
def try
  p yield
rescue Zlib::Error, TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
out = StringIO.new(+"")
w = Zlib::GzipWriter.new(out)
p w.write, w.write("a", :bc, nil, 3), w.write(Text.new), w.write("é", 12)
p w.puts, w.puts([]), w.puts("a", "b\n", [1, [nil, []]], nil), w.puts(Pair.new), w.puts("")
inner = [1]
inner << inner
p w.puts(inner), w.print("x", 1), w.pos
p w.putc("xyz"), w.putc(65), w.putc(321)
try { w.putc(nil) }
try { w.printf("%d-%s\n", 1, 2) }
try { w.printf }
p (w << 1 << "b").equal?(w)
p w.close.equal?(out), w.close, w.closed?, out.closed?
try { w.finish }
try { w.write("a") }
puts Zlib.gunzip(out.string)

out = StringIO.new(+"")
w = Zlib::GzipWriter.new(out)
p w.finish.equal?(out), w.close, out.closed?
p Zlib::GzipWriter.wrap(StringIO.new(+"")) { |g| g.close; 5 }
sink = Sink.new
p Zlib::GzipWriter.new(sink).close.equal?(sink)

src = StringIO.new(Zlib.gzip("a"))
r = Zlib::GzipReader.new(src)
p r.close.equal?(src), r.close, src.closed?
try { r.finish }
src = StringIO.new(Zlib.gzip("a"))
r = Zlib::GzipReader.new(src)
p r.finish.equal?(src), r.close, src.closed?
