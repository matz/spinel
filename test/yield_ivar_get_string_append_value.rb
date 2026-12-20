# An append on a String read out of the block's answer, kept as a value,
# where the block answers an object read out of a mixed Array.
class YigHolder
  def initialize = (@s = +"hi")
end
def yig_mutate
  x = (yield.instance_variable_get(:@s) << "?")
  p x
  x
end
h2 = YigHolder.new
v = [h2, 1][0]
r = yig_mutate { v }
p r
p yig_mutate { YigHolder.new }
def yig_codepoint
  y = (yield.instance_variable_get(:@s) << 33)
  y.size
end
p yig_codepoint { v }
