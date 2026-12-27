# An Array operator's operand whose to_ary answers an Array variable that is still nil is a TypeError, not an empty Array.
class Late
  def initialize = @v = nil
  def set = (@v = [4]; self)
  def to_ary = @v
end
p(([0] + Late.new.set))
p(([0] + Late.new)) rescue p $!
p(([0] | Late.new)) rescue p $!
p([0].concat(Late.new)) rescue p $!
p([0].replace(Late.new)) rescue p $!
p([0] <=> Late.new) rescue p $!
p([0].product(Late.new)) rescue p $!
p([0].zip(Late.new)) rescue p $!
class LS < Late; end
class Ms
  def initialize = @s = nil
  def set = (@s = ["q"]; self)
  def to_ary = @s
end
p Ms.new.set.to_ary
p(["a"] + Ms.new) rescue p $!
p([0] + LS.new) rescue p $!
p([0] & LS.new) rescue p $!
p([0] - nil) rescue p $!
def m(f) = f ? Late.new : nil
p([0] + m(false)) rescue p $!
p([0] + m(true)) rescue p $!
p(["a"] + Ms.new.set, [0].product(Late.new.set), [0].zip(Late.new.set))
