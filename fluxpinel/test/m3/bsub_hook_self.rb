# A method of a class under Array, String or Hash that the runtime calls
# (<=> from sort, max, Comparable; == from include?) has the instance for
# self: a call with no receiver, on self, or by super reaches the builtin.
class Nums < Array
  include Comparable
  def <=>(other) = size <=> other.size
  def total = sum
  def first_of = first
  def mapped = map { |x| x * 2 }
end

a = Nums.new([1, 2, 3])
b = Nums.new([1])
p a < b, a > b
p [a, b].sort.map(&:to_a)
p [a, b].min.to_a, [a, b].max.to_a
p a.total, a.first_of, a.mapped

class Word < String
  include Comparable
  def <=>(other) = self.length <=> other.length
  def shout = upcase
  def twice = self + self
end

x = Word.new("abc")
y = Word.new("z")
p x > y, x < y
p [x, y].sort
p [x, y].max
p x.shout, x.twice

class Side < String
  include Comparable
  def <=>(other) = super
end
p Side.new("a") < Side.new("b")
p [Side.new("b"), Side.new("a")].sort
p Side.new("a") <=> "b"

class Row < Array
  def <=>(other) = super
  def ==(other) = super
end
p Row.new([1]) <=> Row.new([2])
p Row.new([1]) == [1]
p [Row.new([2]), Row.new([1])].sort.map(&:to_a)

class Tab < Hash
  def ==(other) = super
  def keys_of = keys
  def size_of = size
end
t = Tab.new
t[:a] = 1
p t == { a: 1 }, t.keys_of, t.size_of

# A class under a Struct or a Data: its own methods on self.
Pt = Struct.new(:x, :y)
class Pt2 < Pt
  def keys = members
  def vals = values
  def pair = to_a
  def hash_of = to_h
  def count_of = length
  def same(other) = self == other
end
q = Pt2.new(1, 2)
p q.keys, q.vals, q.pair, q.hash_of, q.count_of, q.same(Pt2.new(1, 2))

Dt = Data.define(:a, :b)
class Dt2 < Dt
  def keys = members
  def hash_of = to_h
  def changed = with(a: 9)
  def parts = deconstruct_keys(nil)
  def text = inspect
end
d = Dt2.new(1, 2)
p d.keys, d.hash_of, d.changed, d.parts, d.text

class Pt3 < Pt
  include Comparable
  def <=>(other) = x <=> other.x
  def ==(other) = super
end
p Pt3.new(1, 2) < Pt3.new(2, 0)
p [Pt3.new(2, 0), Pt3.new(1, 2)].sort.map(&:to_a)
p Pt3.new(1, 2) == Pt3.new(1, 2)
