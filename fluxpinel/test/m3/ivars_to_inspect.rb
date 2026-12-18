def show(o) = puts(o.inspect.gsub(/0x\h+/, "X"))

class Priv
  def initialize = (@secret = "s"; @n = 1)
  private def instance_variables_to_inspect = [:@n]
end
show Priv.new

class Pub
  def initialize = (@secret = "s"; @n = 1)
  def instance_variables_to_inspect = [:@n]
end
show Pub.new

class Unset
  def initialize = (@secret = "s"; @n = 1)
  def instance_variables_to_inspect = [:@n, :@zz]
end
show Unset.new

class Empty
  def initialize = (@n = 1)
  def instance_variables_to_inspect = []
end
show Empty.new

class Nil
  def initialize = (@secret = "s"; @n = 1)
  def instance_variables_to_inspect = nil
end
show Nil.new

class Strs
  def initialize = (@n = 1)
  def instance_variables_to_inspect = ["@n", :m]
end
show Strs.new

class Order
  def initialize = (@n = 1; @m = 2)
  def instance_variables_to_inspect = [:@m, :@n]
end
show Order.new

class Custom
  def initialize = (@a = 1)
  def instance_variables_to_inspect = [:@a]
  def inspect = "Custom!"
end
p Custom.new
show [Priv.new]

class Bad
  def initialize = (@n = 1)
  def instance_variables_to_inspect = :@n
end
begin
  show Bad.new
rescue TypeError => e
  puts e.message
end

class Boom
  def initialize = (@n = 1)
  def instance_variables_to_inspect = raise("boom")
end
begin
  show Boom.new
rescue RuntimeError => e
  puts e.message
end

$asked = 0
class Loop
  def initialize = (@me = self; @n = 1)
  def instance_variables_to_inspect = ($asked += 1; [:@me])
end
show Loop.new
p $asked
