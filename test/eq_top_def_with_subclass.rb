# spinel: share
# A later public top-level def == must still be reached on a class whose
# subclass defines its own ==, both directly and through boxed compares.

class Node; end
class Leaf < Node
  def ==(o) = o == 4
end

n = Node.new
l = Leaf.new
p [n == 3, [n].include?(3), [n, 1][0] == 3, l == 4, l == 3]

public def ==(o) = o == 3

p [n == 3, n != 3, n === 3, [n].include?(3), [n, 1][0] == 3, l == 4, l == 3]
