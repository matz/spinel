# A method of TrueClass or FalseClass that keeps its block without yielding
# (it hands it on through an object), called with a block on a Boolean:
# each side's method takes the block as a proc.
class Box
  def initialize(v) = @v = v
  def v = @v
end
class TrueClass
  def bp(&b) = Box.new(b).v.call(self)
end
p true.bp { |v| [v] }
class FalseClass
  def bp(&b) = [b][0].call(:f, self)
end
[true, false].each { |x| p x.bp { |*v| v } }
class TrueClass
  def bz = yield(1)
end
class FalseClass
  def bz(&b) = [b][0].call(2)
end
[true, false].each { |x| p x.bz { |v| v * 10 } }
