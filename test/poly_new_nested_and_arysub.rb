# Regression test for emit_call_new_arms:
# 1) Nested poly.new (a.new(b.new)) where a class defines an instance method #new
# 2) Zero-arg poly.new on Array/Hash subclasses with self-referencing defaults (arysub_box_id)

class Box
  def initialize(v = 1)
    @v = v
  end

  def new(arg = nil)
    "inst:#{@v}:#{arg}"
  end

  def v
    @v
  end

  def to_s
    "Box(#{@v})"
  end
end

def call_nested(a, b)
  a.new(b.new)
end

class BoxArr < Array
  def initialize(x = default_tag)
    @tag = x
    self << x
  end

  def default_tag
    7
  end

  def tag
    @tag
  end
end

class BoxHash < Hash
  def initialize(x = default_val)
    self[:k] = x
  end

  def default_val
    7
  end
end

_s0 = Box.new("seed")
_s1 = BoxArr.new(1)
_s2 = BoxHash.new(2)

p call_nested(Box, Box.new("inner")).v
p call_nested(Box.new("outer"), Box)
p call_nested(Box.new("outer"), Box.new("inner"))

reg = [BoxArr, BoxHash, Box, 42]
a = reg[0].new
h = reg[1].new
p [a.class, a.is_a?(Array), a == [7], a.tag]
p [h.class, h.is_a?(Hash), h[:k], ({ a: 1 }.merge(h))]

# 3) Deeply nested poly.new (must stay linear in emitted C, not 2^N) and preserve left-to-right eval order
def deep_nested(x)
  x.new(x.new(x.new(x.new(x.new(x.new(99))))))
end

p deep_nested(Box).v.v.v.v.v.v
p deep_nested(Box.new("d"))

$order = []
def tap_eval(tag, val)
  $order << tag
  val
end

class PairBox
  attr_reader :a, :b
  def initialize(a, b)
    @a = a
    @b = b
  end
  def new(a, b)
    $order << [:inst, a, b]
    PairBox.new(a, b)
  end
end

[PairBox, PairBox.new(0, 0)].each do |x|
  $order.clear
  v = 1
  r = tap_eval(:recv, x).new(tap_eval(:a0, v), tap_eval(:a1, (v = 2; x.new(v, 3))))
  p [r.a, r.b.a, r.b.b, $order.map { |e| e.is_a?(Array) ? e[0] : e }]
end

# 4) g_pre capture order (poly dispatch in later arg), recv rebound by earlier arg, and splat/kw-splat snapshots
class WrapA
  def wrap(v) = ($order << :wrapA; v)
end
class WrapB
  def wrap(v) = ($order << :wrapB; v)
end
wr = [WrapA.new, WrapB.new][0]
[PairBox, PairBox.new(0, 0)].each do |x|
  $order.clear
  r = tap_eval(:recv, x).new(tap_eval(:a0, 10), wr.wrap(x.new(20, 30)))
  p [r.a, r.b.a, r.b.b, $order.map { |e| e.is_a?(Array) ? e[0] : e }]
end

class KwBox
  attr_reader :v, :k
  def initialize(*args, k: nil, **rest)
    @v = args
    @k = [k, rest]
  end
  def new(*args, k: nil, **rest)
    KwBox.new(*args, k: k, **rest)
  end
end

[KwBox, KwBox.new].each do |x|
  arr = [1]
  kw = { extra: 2 }
  r = x.new(*arr, (arr << 99; x.new(3).v), **kw, k: (kw[:extra] = 88; x.new(4).v))
  p [r.v, r.k]
end

# recv mutated by argv[0] before nested new in argv[1]
[PairBox, PairBox.new(7, 8)].each do |orig|
  cur = orig
  r = cur.new((cur = PairBox.new(9, 9); 5), orig.new(6, 7))
  p [r.a, r.b.a, r.b.b]
end
