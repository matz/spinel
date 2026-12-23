# a step of an operand which yields several values is one member of the Set
require "set"

p Set.new([1, 2].each_with_index)
p Set[[9, 0]] | [1, 2].each_with_index
p Set[[1, 0]].intersect?([1, 2].each_with_index)
p Set[1].intersect?([1, 2].each_with_index)
p Set[1].disjoint?([1, 2].each_with_index)

class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield [3, 4]
    yield 5
    self
  end
end
p Set.new(Pairs.new)
p Set[[1, 2], 5].disjoint?(Pairs.new)

# the block which collects the members returns nil, so a walk which stops
# at a truthy value goes on to the end
class Finder
  include Enumerable
  def each
    yield 3 and return self
    yield 1 and return self
    self
  end
end
p Set.new(Finder.new)

# an Array, a Range and a Hash yield one value a step
p Set.new(1..3), Set.new({ a: 1, b: 2 })
p Set[2].disjoint?([1, 2]), Set[4].disjoint?(1..3), Set[[:a, 1]].intersect?({ a: 1 })
