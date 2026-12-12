# A display method (to_s, inspect) that is an alias of a method whose
# parameters are all optional is called with the defaults.
class Node
  def to_sexp(indent = 0) = "node#{indent}"
  alias to_s to_sexp
end
p "#{Node.new}"
puts Node.new
puts Node.new.to_s(2)

class Leaf
  def show(prefix = "<", suffix = ">") = "#{prefix}leaf#{suffix}"
  alias_method :inspect, :show
  alias_method "to_s", "show"
end
p Leaf.new
p [Leaf.new, 1]
puts "#{Leaf.new}!"
puts Leaf.new.inspect("[", "]")

items = [Node.new, Leaf.new][ARGV.size]
puts "#{items}"
