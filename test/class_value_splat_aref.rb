def s(h, *a) = h[*a]
p s(Array), s(Hash), s(Dir)
p s(Array, 1, 2, 3)
class Below < Array; end
p s(Below, 1)
p s(Below, 1, 2, 3).class
p s(Hash, :a, 1, :b, 2)
p s(Dir, "no-such-directory/*.rb")

class Own
  def self.[](*args) = [:own, args]
end
Pair = Struct.new(:a, :b)
def mixed(h, *args) = h[*args]
p mixed(Own, 1, 2, 3)
p mixed(Pair, 1, 2)
p mixed(Array, 1, 2, 3)
p mixed(Hash)
p mixed(Below, 1)
p mixed([3, 4], 1)
p mixed({a: 5}, :a)

class Bag < Hash; end
class Box < Array
  def self.[](*args) = [:custom, args]
end
def pick(k, *args) = k[*args]
p pick(Bag, :foo, 2)
p pick(Box, 1)
p pick(Array, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10)
def around(k, *args) = k[1, *args, 4]
p around(Array, 2, 3)
