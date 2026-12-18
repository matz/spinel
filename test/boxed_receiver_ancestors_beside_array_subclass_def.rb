# A method object of ancestors on a value that may be a program object or a
# class: the program's def answers its Array subclass, the class Class's
# Array, both read through one boxed value.
class NodeSet < Array
end
class Node
  def ancestors(selector = nil)
    NodeSet.new([self])
  end
  def included_modules = 7
end
[Node.new, String].each do |r|
  m = r.method(:ancestors)
  p m.call.size
  p r.ancestors.class
  x = r.included_modules
  p x.is_a?(Array) ? x.include?(Kernel) : x
end
