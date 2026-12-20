# entries and to_h on a value known only at run time, an instance of a class
# that includes Enumerable: the elements its each yields, several values of
# one yield as one element.
class Pairs
  include Enumerable
  def initialize(n) = @n = n
  def each
    @n.times { |i| yield "k#{i}", i }
  end
end

class Elements
  include Enumerable
  def initialize(*list) = @list = list
  def each
    @list.each { |x| yield x }
  end
end

# a to_a of its own is not what entries and to_h read
class OwnToA
  include Enumerable
  def each
    yield :a, 1
    yield :b, 2
  end
  def to_a = [:mine]
end

# its own methods come first
class Own
  include Enumerable
  def each = yield(1, 2)
  def entries = [:own]
  def to_h = { own: 1 }
end

# each alone is no Enumerable
class Bare
  def each
    yield 1, 2
  end
end

module Walk
  include Enumerable
  def each = yield(9, 8)
end
class Mixed
  include Walk
end
class Sub < Pairs; end
Point = Struct.new(:x, :y)

class Convertible
  def initialize(a, b) = (@a, @b = a, b)
  def to_ary = [@a, @b]
end

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

[Pairs.new(2), Pairs.new(0), Sub.new(1), Elements.new([1, 2], [3, 4]), OwnToA.new, Own.new, Bare.new, Mixed.new,
 Point.new(1, 2), [[5, 6]], { c: 3 }, nil, "s"].each do |o|
  show("entries") { o.entries }
  show("to_h") { o.to_h }
  show("&.") { [o&.entries, o&.to_h] }
end

# each pair is checked, and converted by to_ary
[Elements.new([1, 2], :x), Elements.new(7), Elements.new(nil), Elements.new([1, 2, 3]), Elements.new([1]),
 Elements.new(Convertible.new(5, 6)), Elements.new(["k", 1], ["k", 2]), 0].each do |o|
  show("pairs") { o.to_h } unless o.is_a?(Integer)
end

# a pair is taken as it is when its turn comes: a later to_ary does not change it
class Meddler
  def initialize(pair) = @pair = pair
  def to_ary
    @pair[1] = 99
    [:c, 3]
  end
end
first = [:a, 1]
[Elements.new(first, Meddler.new(first)), 0].each { |o| p o.to_h unless o.is_a?(Integer) }

# a String subclass's instance is the key itself, a String's is a frozen copy
class Key < String; end
key = Key.new("a")
plain = +"b"
[Elements.new([key, 1]), Elements.new([plain, 1]), 0].each do |o|
  next if o.is_a?(Integer)
  kept = o.to_h.keys.first
  p kept.class, kept.equal?(key), kept.equal?(plain), kept.frozen?
end

# ...and is stored as it was when a later to_ary changes it
class Renamer
  def initialize(key) = @key = key
  def to_ary
    @key.replace("b")
    ["b", 2]
  end
end
kept = Key.new("a")
[Elements.new([kept, 1], Renamer.new(kept)), 0].each { |o| p o.to_h.size unless o.is_a?(Integer) }

# a Hash of Symbol keys is used as one
[OwnToA.new, 0].each do |o|
  next if o.is_a?(Integer)
  h = o.to_h
  h[:c] = 3
  p h[:a], h.key?(:b), h.map { |k, v| [k, v] }, h.merge({ d: 4 }), h == { a: 1, b: 2, c: 3 }, h.transform_values { |v| v * 2 }
end

# the result is a new Array, and survives a collection
many = [Pairs.new(3000), 1].first
list = many.entries
hash = many.to_h
GC.start
p list.size, list.last, hash.size, hash["k2999"]
p many.entries.equal?(many.entries)
