# A user object whose class compares, looked up in a typed Integer or Float
# Array: CRuby asks `element == object`, which Integer#== and Float#== hand
# to the object's own ==, and the pattern forms (any?, all?, none?, one?)
# ask `object === element`. These used to be refused at compile time.
class Coin
  def initialize(v) = @v = v
  def ==(o) = o == @v
end

class Near
  include Comparable
  def <=>(o) = 1 <=> o
end

class Pat
  def ===(o) = o > 1
end

ints = [0, 1, 0]
p ints.count(Coin.new(0))
p ints.include?(Coin.new(1)), ints.include?(Coin.new(7))
p ints.index(Coin.new(1)), ints.rindex(Coin.new(0)), ints.find_index(Coin.new(9))
p ints.any?(Coin.new(1)), ints.all?(Coin.new(1)), ints.none?(Coin.new(1)), ints.one?(Coin.new(1))

floats = [1.0, 2.0]
p floats.count(Coin.new(1.0)), floats.include?(Coin.new(2.0)), floats.index(Coin.new(2.0))

# Comparable's == is the object's <=> answering 0
p [1, 2, 3].count(Near.new), [1, 2, 3].include?(Near.new), [1, 2, 3].index(Near.new)

# a class with only === is never == an Integer: count and include? miss,
# the pattern forms match
p [1, 2, 3].count(Pat.new), [1, 2, 3].include?(Pat.new)
p [1, 2, 3].any?(Pat.new), [1, 2, 3].all?(Pat.new)

# String#== asks an object without #to_str nothing
p ["a", "b"].count(Coin.new("a"))

# Hash#value? asks `value == object`, pair by pair
h = { 1 => 2, 3 => 4 }
p h.value?(Coin.new(4)), h.value?(Coin.new(5)), h.has_value?(Pat.new)
p({ "a" => "b" }.value?(Coin.new("b")))

# the quantifiers stop once their answer is decided: a later === never runs
class Stop
  def initialize(hit) = @hit = hit
  def ===(x) = x == 1 ? @hit : raise("reached")
end
p [1, 2].any?(Stop.new(true)), [1, 2].none?(Stop.new(true)), [1, 2].all?(Stop.new(false))
class Two
  def ===(x) = x < 3 ? true : raise("reached")
end
p [1, 2, 3].one?(Two.new)

# all? counts misses, so an === that empties the array answers true
class Empties
  def initialize(a) = @a = a
  def ===(x) = (@a.clear; true)
end
ea = [1, 2, 3]
p ea.all?(Empties.new(ea))

# index reads the length again after each ==
class Grows
  def initialize(a) = @a = a
  def ==(o) = (@a << 2 if o == 1 && @a.size == 1; o == 2)
end
ga = [1]
p ga.index(Grows.new(ga)), ga

# a literal nil pattern on arrays that never held nil: all? misses
p [1, 2].all?(nil), [1.5].all?(nil), [1, 2].none?(nil)
