# A Symbol a block argument can hold, read through an instance variable that
# initialize writes, comes from the `new` calls of that class: a `new` of
# another class of the program, given a Hash literal here, passes nothing
# to it, and does not make the block argument a possible Hash.
class Mapper
  def initialize(f)
    @f = f
  end

  def run(xs) = xs.map(&@f)
end

class Bag
  def initialize(attrs)
    @attrs = attrs.dup
  end

  def size = @attrs.size
end

p Mapper.new(:upcase).run(%w[a b])
p Mapper.new(:succ).run([1, 2])
p Bag.new({ "a" => 1, "b" => 2 }).size
p Mapper.new(->(x) { x * 2 }).run([3])
