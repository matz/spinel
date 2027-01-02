# spinel: share
# A `Kernel#==` defined later in the file must not run for nil receivers on
# earlier lines, whether on a Struct or a class with its own `==`.

Node = Struct.new(:val, :nxt)

def sum(n)
  s = 0
  while n != nil
    s += n.val
    n = n.nxt
  end
  s
end

list = Node.new(1, Node.new(2, nil))
puts sum(list)

class A
  def ==(o) = o.is_a?(A)
end

def cmp(x) = x == 5
p cmp(nil)
p cmp(A.new)

module Kernel
  def ==(o) = true
end
puts "after"
