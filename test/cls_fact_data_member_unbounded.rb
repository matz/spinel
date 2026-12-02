# Regression test for #13377: class-facts hubs and indexed unbounded dispatch
# across Data, Struct, and Enumerable (each) classes.

class Tag
  attr_reader :label
  def initialize(label)
    @label = label
  end
  def ==(other)
    other.is_a?(Tag) && @label == other.label
  end
  def eql?(other)
    other.is_a?(Tag) && @label == other.label
  end
  def hash
    @label.hash
  end
  def ping
    "tag:#{@label}"
  end
end

class Alt
  def ping
    "alt"
  end
end

D0 = Data.define(:a, :b)
D1 = Data.define(:a, :b)
D2 = Data.define(:a, :b)
D3 = Data.define(:a, :b)
D4 = Data.define(:a, :b)
D5 = Data.define(:a, :b) do
  def deconstruct
    [Alt.new]
  end
end

S0 = Struct.new(:x, :y)
S1 = Struct.new(:x, :y)
S2 = Struct.new(:x, :y)
S3 = Struct.new(:x, :y)

class Bag
  include Enumerable
  def initialize(v)
    @v = v
  end
  def each
    yield @v
  end
end

class Box
  def d0 = D0.new(Tag.new("t0"), 1)
  def d5 = D5.new(Tag.new("t5"), 2)
  def s0 = S0.new(Tag.new("s0"), 3)
  def bag = Bag.new(Tag.new("b0"))
end

def dyn_name(i)
  %w[d0 d5 s0 bag][i]
end

box = Box.new
# Unbounded receivers (dynamic send -> closed-world f->every):
# scalar builtin calls (.hash, .==) must still wake Tag#hash / Tag#== via rvis.
r0 = box.send(dyn_name(0))
r0b = box.send(dyn_name(0))
puts r0 == r0b
puts r0.hash == r0b.hash

# Non-scalar builtin calls (.deconstruct, .to_a, .first, .map) must preserve member and each flows.
puts box.send(dyn_name(0)).deconstruct[0].ping
puts box.send(dyn_name(1)).deconstruct[0].ping
puts box.send(dyn_name(2)).to_a[0].ping
puts box.send(dyn_name(3)).first.ping
puts box.send(dyn_name(3)).map { |e| e.ping }.join(",")

# Wide non-every receiver set exercising per-pool hubs (pool_dh / pool_eh).
wide = [
  D0.new(Tag.new("w0"), 0), D1.new(Tag.new("w1"), 1),
  D2.new(Tag.new("w2"), 2), D3.new(Tag.new("w3"), 3),
  D4.new(Tag.new("w4"), 4), S0.new(Tag.new("w5"), 5),
  S1.new(Tag.new("w6"), 6), S2.new(Tag.new("w7"), 7),
  S3.new(Tag.new("w8"), 8)
]
puts wide[0].deconstruct[0].ping
puts wide[5].to_a[0].ping
puts wide[0].hash.is_a?(Integer)
