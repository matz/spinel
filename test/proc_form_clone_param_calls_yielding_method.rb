# A yielding method called through its proc-form clone, whose parameter
# defaults to self, calls another yielding method on that parameter (or on
# a local the parameter writes): the call dispatches by class to the
# callee's own clone, which has to be made although no other call needs it.
class Node
  def a?(param0 = self)
    block_given? ? yield : true
  end

  def b?(param0 = self)
    node = param0
    return unless node.a?
    block_given? ? yield : true
  end
end
class Other < Node; end
[Node.new, Other.new].each { |n| p n.b?; p n.b?(Node.new) }

class Leaf
  def a?
    yield if block_given?
    true
  end

  def b?(node = self)
    node.a?
    yield if block_given?
  end
end
[Leaf.new].each { |n| p n.b? }

class Small
  def a?(x) = x > 1
  def b?
    return unless a?(1)
    block_given? ? yield : true
  end
end
p Small.new.b?
