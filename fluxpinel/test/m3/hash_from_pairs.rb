# Hash[] takes pairs by to_ary, and says which element is no pair
class Pair
  def initialize(*a) = @a = a
  def to_ary = @a
end
class HashLike
  def to_hash = {h: 1}
end
class NoPair
  def to_ary = nil
end
class BadPair
  def to_ary = 1
end
class RaisePair
  def to_ary = raise("in to_ary")
end
class List
  def to_ary = [[1, 2], Pair.new(3, 4)]
end
class Sub < Hash; end
# (true, false and nil are given by their value)
def t = p((yield rescue [$!.class, $!.message]))
t { Hash[[[1, 2], Pair.new(3, 4), Pair.new(5)]] }
t { Hash[[Pair.new(1, [2, 3])]] }
t { Hash[List.new] }
t { Hash[HashLike.new] }
t { Hash[[]] }
t { Hash[[[]]] }
t { Hash[[[1, 2, 3]]] }
t { Hash[[Pair.new]] }
t { Hash[[Pair.new(1, 2, 3)]] }
t { Hash[[1]] }
t { Hash[[[1, 2], nil]] }
t { Hash[[[1, 2], :a, 5]] }
t { Hash[["ab"]] }
t { Hash[[true]] }
t { Hash[[[1, 2], false]] }
t { Hash[[{a: 1}]] }
t { Hash[[Object]] }
t { Hash[[NoPair.new]] }
t { Hash[[BadPair.new]] }
t { Hash[[RaisePair.new]] }
t { Sub[[Pair.new(1, 2)]].class }
t { catch(:out) { Hash[[Class.new { def to_ary = throw(:out, :thrown) }.new]] } }
t { Hash[Array.new(50) { |i| Pair.new("k#{i}", [i]) }].sum { |k, v| k.size + v[0] } }
