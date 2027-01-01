# A built-in's method handed a block held in a local or an instance variable:
# nil there is no block, a Proc there is the block.
Pt = Struct.new(:x, :y)
class Bag
  include Enumerable
  def each
    return to_enum(:each) unless block_given?
    yield 3
    yield 1
    self
  end
end

def scan(s, &b)
  t = b
  s.scan(/\w/, &t)
end
p scan("ab c")
scan("ab") { |x| p x }

def numbered(e, n, &b)
  t = b
  e.with_index(n, &t)
end
p numbered([3, 1].each, 1).to_a, numbered([3, 1].map, 1) { |x, i| x * i }

def members(s, &b)
  t = b
  s.each(&t)
end
p members(Pt.new(3, 4)).to_a
members(Pt.new(3, 4)) { |x| p x }

def pairs(s, &b)
  t = b
  s.each_pair(&t)
end
p pairs(Pt.new(3, 4)).to_a
pairs(Pt.new(3, 4)) { |k, v| p [k, v] }

def hashed(s, &b)
  t = b
  s.to_h(&t)
end
p hashed(Pt.new(3, 4)), hashed(Pt.new(3, 4)) { |k, v| [k.to_s, v + 1] }

def found(o, &b)
  t = b
  o.find(&t)
end
p found(Bag.new).class, found(Bag.new) { |x| x < 3 }

class Held
  def initialize(&b) = @b = b
  def scan(s) = s.scan(/\w/, &@b)
  def drop(a) = a.delete(9, &@b)
  def values(h) = h.transform_values(&@b)
  def around(e) = e.cycle(2, &@b)
  def numbered(e) = e.with_index(&@b)
  def members(s) = s.each(&@b)
  def found(o) = o.find(&@b)
end
h = Held.new
p h.scan("ab"), h.drop([1, 9]), h.drop([1]), h.values({ a: 1 }).class
p h.around([3, 1].each).to_a, h.numbered([5].each).to_a, h.members(Pt.new(1, 2)).to_a, h.found(Bag.new).class
p Held.new { |x| "no #{x}" }.drop([1]), Held.new { |x| x + 1 }.values({ a: 1 })
Held.new { |x| p x }.around([3, 1].each)
Held.new { |x| p x }.scan("yz")
Held.new { |x| p x }.members(Pt.new(1, 2))
p Held.new { |x, i| [i, x] }.numbered([5].map), Held.new { |x| x == 1 }.found(Bag.new)
