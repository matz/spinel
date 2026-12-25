# A nested target list given a value that is no Array
(a, b), c = 1; p [a, b, c]
((a, b), c), d = 1; p [a, b, c, d]
(a, b), c = nil; p [a, b, c]
((a, b), c), (d, (e,), (f, (g, h))) = 1
p [a, b, c, d, e, f, g, h]
(a, *b), c, (*d, (e, *f, g)) = 1
p [a, b, c, d, e, f, g]
def m(*x) = yield(*x)
p m(1, 2) { |a, (b, (c, d))| [a, b, c, d] }
p m(1, 2) { |a, ((b, c), d)| [a, b, c, d] }
a, (b, (c, d)) = 1, 2
p [a, b, c, d]
a, (b, (c, d)) = 1, [2, 3]
p [a, b, c, d]
a, (b, (c, d)) = 1, [2, [3, 4]]
p [a, b, c, d]
a, ((b, *c), d) = 1, 2
p [a, b, c, d]
(a, b), c = nil
p [a, b, c]
class Pt
  attr_accessor :x, :y
end
o = Pt.new
h = {}
(o.x, h[:k]), @iv = 7
p o.x, h, @iv
r = ((a, b), c = "s")
p r, a, b, c
*z, (a, b) = 5
p z, a, b
def one = 9
(a, b), c = one
p a, b, c
# (the value is read before the rest target's writer runs)
$scalar = 1
class Sink
  attr_reader :got
  def x=(v)
    @got = v
    $scalar += 1
  end
end
sink = Sink.new
*sink.x, (a, b) = $scalar
p a, b, sink.got, $scalar
*sink.x, c = $scalar
p c, $scalar
@d = 0
*sink.x, @d, e = $scalar
p @d, e, $scalar
$s = "q"
class Sink
  def y=(v)
    $s = "changed"
  end
end
*sink.y, f = $s
p f, $s
