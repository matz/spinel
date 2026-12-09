# A program's own instance_variable_set, here in Kernel, sets nothing:
# after K.allocate, a run of it leaves the ivars unset, and they read nil
module Kernel
  def instance_variable_set(name, value) = nil
end

class K
  attr_reader :x, :on
  def initialize = (@x = 1; @on = true)
end

o = K.allocate
o.instance_variable_set(:@x, 2)
o.instance_variable_set(:@on, false)
p o.x, o.on
q = K.new
q.instance_variable_set(:@x, 3)
p q.x, q.on
