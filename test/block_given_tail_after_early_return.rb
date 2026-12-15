# A method whose tail is `block_given? ? yield : value`, called without a
# block, answers what its earlier `return` answers when it leaves there:
# nil for a bare `return unless cond`. The call without a block was typed
# from the tail's else arm alone, and answered false for that nil.
class Node
  def a?(x) = x > 1

  def b?
    return unless a?(1)
    block_given? ? yield : true
  end

  def c?(x)
    return :early if x == 0
    if block_given?
      yield x
    else
      x * 2
    end
  end
end
p Node.new.b?
p Node.new.b? { 5 }
v = Node.new.b?
p v
p Node.new.c?(0), Node.new.c?(3), Node.new.c?(3) { |x| x + 1 }
