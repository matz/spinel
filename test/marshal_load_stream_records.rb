# Marshal.load from an IO: data that ends in a record's bytes, a negative
# length, the IO's timeout, and two loads that wait for their streams in turn.
def closed_pipe(s)
  r, w = IO.pipe
  w.write(s); w.close
  r
end
def e = (p yield) rescue p([$!.class, $!.message])
["\x04\x08\"\x06", "\x04\x08:\x06", "\x04\x08f\x06", "\x04\x08/\x06", "\x04\x08/\x06a", "\x04\x08/\x00", "\x04\x08c\x06", "\x04\x08l+\x06", "\x04\x08l+\x06a", "\x04\x08i\x01",
 "\x04\x08\"\xfa", "\x04\x08:\xfa", "\x04\x08f\xfa", "\x04\x08c\xfa", "\x04\x08/\xfa", "\x04\x08l+\xfa", "\x04\x08[\xfa", "\x04\x08{\xfa"].each do |s|
  e { Marshal.load(s) }
  e { Marshal.load(closed_pipe(s)) }
end

r, w = IO.pipe
r.timeout = 0.05
e { Marshal.load(r) }
w.write("\x04\x08[\x07i\x06")
e { Marshal.load(r) }

# each load keeps the Hash an object and the Array share as one, whichever
# load began last
class Both
  attr_reader :a
  def initialize = @a = {"k" => 1}
end
b = Both.new
data = Marshal.dump([b, b.a, b.a])
def one?(io)
  x = Marshal.load(io)
  o = x[0]
  o.is_a?(Both) && o.a.equal?(x[1]) && x[1].equal?(x[2])
end
r1, w1 = IO.pipe
r2, w2 = IO.pipe
t1 = Thread.new { one?(r1) }
w1.write(data.byteslice(0, 5))
sleep 0.05
t2 = Thread.new { one?(r2) }
w2.write(data.byteslice(0, 5))
sleep 0.05
w1.write(data.byteslice(5, data.bytesize))
p t1.value
w2.write(data.byteslice(5, data.bytesize))
p t2.value
