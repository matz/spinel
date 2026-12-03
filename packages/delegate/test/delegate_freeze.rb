require "delegate"
# freeze is 0.6.1's: the target and the delegator itself, so a frozen
# delegator takes no new target, and a dup of one is not frozen
class Pt
  def initialize(x) = @x = x
  def x = @x
end
d = SimpleDelegator.new(Pt.new(1))
p d.frozen?
p d.freeze.equal?(d)
p d.frozen?, d.__getobj__.frozen?
begin
  d.__setobj__(Pt.new(2))
  p :retargeted
rescue FrozenError
  p FrozenError
end
p d.x
e = d.dup
p e.frozen?, e.x
e.__setobj__(Pt.new(3))
p e.x
c = d.clone
p c.frozen?, c.x
p d.clone(freeze: false).frozen?
