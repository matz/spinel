# spinel: share
# A subclass whose `==` initially answers a boolean and is later redefined to
# answer an integer must agree on the call site's return type when `!=` takes
# a boxed operand, whether the base `==` yields or takes an optional parameter.
class YieldBase
  def ==(o) = (yield if block_given?; true)
end
class YieldSub < YieldBase
  def ==(o) = (yield if block_given?; false)
end
class OptBase
  def ==(o, extra = 1) = true
end
class OptSub < OptBase
  def ==(o, extra = 1) = (yield if block_given?; false)
end

yb = YieldBase.new
yx = [yb, 1][0]
ob = OptBase.new
ox = [ob, 1][0]
p yb != yx
p ob != ox

class YieldSub
  def ==(o) = (yield if block_given?; 42)
end
class OptSub
  def ==(o, extra = 1) = (yield if block_given?; 42)
end

p YieldSub.new != yx
p OptSub.new != ox
