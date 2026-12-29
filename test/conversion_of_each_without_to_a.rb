# Array(), a splat and the other conversions by to_a ask for a to_a: an object with an #each alone has none, and is one
# element. zip, Set, chain and an Enumerator over the object need the #each and no more
class Bag
  def each
    yield 1
    yield 2
  end
end
class SubBag < Bag; end
class Listed
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class Hidden < Bag
  private def to_a = [7, 8]
end
class NilToA < Bag
  def to_a = nil
end
class NilToAry < Bag
  def to_ary = nil
end
class Missing < Bag
  def method_missing(name, *args) = name == :to_a ? [7, 8] : super
  def respond_to_missing?(name, all = false) = name == :to_a || super
end
class Undefined < Listed
  undef_method :to_a
end
Pair = Struct.new(:x, :y) do
  def each = yield(3)
end
class Later < Bag; end
class Later; include Enumerable; end

def show(x) = x.is_a?(Array) ? x.map { |e| show(e) } : (x.is_a?(Integer) || x.nil? ? x : x.class.name)
def rest(*all) = all
def try
  show(yield)
rescue TypeError, NoMethodError => e
  e.class
end
def conversions(b)
  p [try { Array(b) }, try { [*b] }, try { [0, *b, 9] }, try { rest(0, *b) }]
  p try { x, y = *b; [x, y] }, try { x, y = b; [x, y] }, try { all = *b; all }
  p try { case 1 when *b then 1 else 0 end }, try { [3, 4, 5].values_at(*b) }
  p try { [[0], b].flatten }
end
def walks(b)
  p try { [0].zip(b) }, try { [0, 1].zip(b, [5, 6]) }, try { (0..1).zip(b) }
  p try { Set.new(b).to_a }, try { (Set[1, 5] & b).to_a }, try { (Set[5] | b).to_a }
  p try { Enumerator::Chain.new([0], b).to_a }, try { [0].lazy.zip(b).to_a }
  p try { b.to_enum.to_a }, try { b.to_enum.next }
  p try { for x in b do p x end; nil }
end
OBJECTS = [Bag.new, SubBag.new, Listed.new, Hidden.new, NilToA.new, NilToAry.new, Missing.new, Undefined.new, Pair.new(1, 2), Later.new]
OBJECTS.each do |b|
  puts b.class
  conversions(b)
  walks(b)
end

puts "typed"
b = Bag.new
p show(Array(b)), show([*b]), show(rest(*b)), [0].zip(b), Set.new(b).size
x, y = *b
p show(x), y
p show(Array(Missing.new)), show(Array(Hidden.new)), show(Array(Listed.new)), show(Array(Pair.new(1, 2)))
plain = OBJECTS[0]
%i[map first sum include? count min to_a].each { |m| p [m, plain.respond_to?(m)] }
p try { plain.sum }, try { plain.include?(1) }

# A Struct with an #each of its own converts to its members, and its Enumerable methods walk that #each.
class WalksOwn < Struct.new(:a, :b)
  def each; yield 7; yield 8; yield 9; end
end
[WalksOwn.new(1, 2), 1].first(1).each do |w|
  p [*w], Array(w), w.size
  p w.first, w.include?(8), w.min, w.reduce(:+), w.find_index(8)
  p w.cycle(2).to_a, w.cycle.first(4), w.zip([1, 2, 3]), [1, 2, 3].zip(w)
end
