# --emit-rbs writes the modules a class includes, extends and prepends, a
# program's module by its path and a core one as written, so the RBS class
# answers what they bring (`<` from Comparable, `map` from Enumerable).
module Shop
  module Named
    def label = "named"
  end
end
module Loud
  def label = super.upcase
end
module Maker
  def make = new(1)
end
class Cmp
  include Comparable
  include Shop::Named
  prepend Loud
  extend Maker
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
end
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
p Cmp.new(1) < Cmp.new(2)
p Cmp.make.v
p Cmp.new(3).label
p Bag.new.map { |x| x * 2 }
