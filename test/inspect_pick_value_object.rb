# The default inspect of a small object that has no pointer of its own
# calls the instance_variables_to_inspect of its class (Ruby 4.0) when the
# call is written as a chain, a condition or an argument.
def mask(s) = s.gsub(/0x\h+/, "X")

class G
  def initialize = (@secret = "s"; @n = 1)
  private def instance_variables_to_inspect = [:@n]
end

class Pub
  def initialize = (@secret = "s"; @n = 1)
  def instance_variables_to_inspect = [:@n]
end

class Empty
  def initialize = (@n = 1)
  def instance_variables_to_inspect = []
end

class Nil
  def initialize = (@secret = "s"; @n = 1)
  def instance_variables_to_inspect = nil
end

class Unset
  def initialize = (@secret = "s"; @n = 1)
  def instance_variables_to_inspect = [:@n, :@zz]
end

class Order
  def initialize = (@n = 1; @m = 2)
  def instance_variables_to_inspect = [:@m, :@n]
end

class Bad
  def initialize = (@n = 1)
  def instance_variables_to_inspect = :@n
end

puts G.new.inspect.sub(/0x\h+/, "X")
puts mask(Pub.new.inspect)
puts mask(Empty.new.inspect)
puts mask(Nil.new.inspect)
puts mask(Unset.new.inspect)
puts mask(Order.new.inspect)
g = G.new
puts mask("#{g.inspect}!")
puts mask(g.inspect).size
begin
  puts Bad.new.inspect.sub(/0x\h+/, "X")
rescue TypeError => e
  puts e.message
end

class Gc
  def initialize = (@secret = "s"; @n = 1)
  private def instance_variables_to_inspect = [:@n]
end
t = 0
3000.times { t += Gc.new.inspect.size; x = "y" * 50 }
puts t > 0
