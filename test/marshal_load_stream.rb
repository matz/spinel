# spinel: int64
# Marshal.load of an IO reads one value and leaves the bytes after it; a
# stream that ends inside a value raises.
class Pt
  attr_reader :x
  def initialize(x) = @x = x
end
vals = [nil, true, 7, -300, 70000, 2**40, 2**80, 1.5, "héllo", "b\xffn".b, :sym, [1, [2, "x"]], {a: 1, "b" => [2]}, "a" * 70000, (1..500).to_a, Time.at(0).utc]
r, w = IO.pipe
th = Thread.new { vals.each { |v| w.write(Marshal.dump(v)) }; w.write(Marshal.dump(Pt.new(5))); w.write("rest"); w.close }
p vals.all? { |v| Marshal.load(r) == v }
p Marshal.load(r).x
p r.read
th.join
IO.pipe do |r2, w2|
  w2.write(Marshal.dump(7))
  p Marshal.load(r2)
  w2.write(Marshal.dump([1, "a"]))
  p Marshal.load(r2, ->(x) { x }, freeze: true).frozen?
end
path = "#{ENV["TMPDIR"] || "/tmp"}/spinel_marshal_load_stream_#{$$}"
File.binwrite(path, Marshal.dump([1, 2]) + Marshal.dump(:two))
File.open(path, "rb") { |f| p Marshal.load(f), Marshal.load(f), f.eof?; (Marshal.load(f) rescue p $!) }
File.delete(path)

def closed_pipe(s)
  r, w = IO.pipe
  w.write(s); w.close
  r
end
def e = (p yield) rescue p([$!.class, $!.message])
e { Marshal.load(closed_pipe("")) }
e { Marshal.load(closed_pipe("\x04")) }
e { Marshal.load(closed_pipe("\x04\x08")) }
e { Marshal.load(closed_pipe("\x04\x08[")) }
e { Marshal.load(closed_pipe("\x04\x08[\x07i\x06")) }
e { Marshal.load(closed_pipe("\x04\x08\"\x0aab")) }
e { Marshal.load(closed_pipe("\x04\x08:\x0aab")) }
e { Marshal.load(closed_pipe("\x04\x08i\x02\x01")) }
e { Marshal.load(closed_pipe("\x04\x08f\x0a1.")) }
e { Marshal.load(closed_pipe("\x04\x08l+\x0a12")) }

# a Regexp, whose source and options come ahead of its encoding, from a pipe
# still open: nothing is read past it
IO.pipe do |r3, w3|
  w3.write(Marshal.dump(/ab+c/i))
  x = Marshal.load(r3)
  p x, x.match?("xABBC") if x.is_a?(Regexp)
  w3.write(Marshal.dump([/a/, /é/x, /a/, "end"]))
  p Marshal.load(r3)
  w3.write(Marshal.dump(9))
  p Marshal.load(r3)
end
e { Marshal.load(closed_pipe(Marshal.dump(/abc/)[0, 6])) }
e { Marshal.load(closed_pipe(Marshal.dump(/abc/)[0, 10])) }
