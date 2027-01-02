# remove_method uncovers the method the superclass has: Struct's, a member's
# reader, Data's or an exception's.
class Pt < Struct.new(:a, :b)
  def to_s = "own"
  def ==(o) = :own
  def to_a = :own
  def sum = :own
  def each = :own
  def size = :own
  def [](i) = :own
  def a = :own
  def b=(v)
    super(v * 10)
  end
end
x = Pt.new(1, 2)
y = Pt.new(1, 2)
x.b = 3
p x.to_s, x == y, x.to_a, x.sum, x.each, x.size, x[0], x.a, x.b
class Pt
  remove_method :to_s, :==, :to_a, :sum, :each, :size, :[], :a, :b=
end
x.b = 2
p x.to_s, x == y, x.to_a, x.sum, x.size, x[0], x.a, x.b
x.each { |v| p v }

# Struct.new with a block, the removal sent from outside
Seg = Struct.new(:from, :to) do
  def sum = 9
  def inspect = "own"
  def from = :own
end
s = Seg.new(1, 2)
p s.sum, s, s.from
Seg.remove_method :sum, :inspect
Seg.send(:remove_method, :from)
p s.sum, s
begin
  s.from
rescue NoMethodError => e
  puts e.message
end

Dt = Data.define(:n) do
  def to_s = "own"
  def to_h = :own
end
d = Dt.new(n: 1)
p d.to_s, d.to_h
class Dt
  remove_method :to_s, :to_h
end
p d.to_s, d.to_h

# through a class between, one removal at a time
class Base < StandardError
  def message = "base"
end
class Leaf < Base
  def message = "leaf"
end
def told
  yield
rescue => e
  [e.class, e.message]
end
p told { raise Leaf, "m" }
class Leaf
  remove_method :message
end
p told { raise Leaf, "m" }
class Base
  remove_method :message
end
p told { raise Leaf, "m" }, told { raise Base }

# and a def after it takes over again
class Pt
  def to_s = "again"
end
p x.to_s, "#{x}"
