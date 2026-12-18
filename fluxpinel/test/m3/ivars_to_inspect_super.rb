class A
  def initialize = (@x = 1; @y = 2)
  def instance_variables_to_inspect = super
end
p A.new.inspect.sub(/0x\h+/, "X")
class B
  def initialize = (@x = 1; @y = 2)
  private def instance_variables_to_inspect = (super || []) + [:@x]
end
p B.new.inspect.sub(/0x\h+/, "X")
$n = 0
class Loop
  def initialize = (@me = self; @z = 3)
  def instance_variables_to_inspect = ($n += 1; $n == 1 ? [:@me] : [])
end
p Loop.new.inspect.gsub(/0x\h+/, "X"), $n
class Count
  def initialize = (@self = self)
  def instance_variables_to_inspect = ($c = ($c || 0) + 1; [:@self])
end
p Count.new.inspect.gsub(/0x\h+/, "X"), $c
class E
  def initialize = @q = 1
  def instance_variables_to_inspect = []
end
p E.new.inspect.sub(/0x\h+/, "X")
