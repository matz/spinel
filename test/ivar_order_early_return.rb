# An initialize that can return before its last first write proves no order:
# the ivars it skips are assigned later, in the caller's order.
class A
  def initialize(skip) = (@z = 1; return if skip; @b = 2; @a = 3)
  def ab = (@a = 5; @b = 6; self)
end
p A.new(true).ab.instance_variables
p A.new(false).instance_variables

# a return in a block, and one under a condition on the way to a write
class B
  def initialize(skip)
    @z = 1
    [1].each { return if skip }
    @b = 2
    @a = 3
  end
  def ab = (@a = 5; @b = 6; self)
end
p B.new(true).ab.instance_variables
p B.new(false).instance_variables

# a return after every ivar is entered changes nothing: the order is proven
class C
  def initialize(skip) = (@z = 1; @b = 2; @a = 3; return if skip)
  def ab = (@a = 5; @b = 6; self)
end
p C.new(true).ab.instance_variables
p C.new(false).instance_variables
