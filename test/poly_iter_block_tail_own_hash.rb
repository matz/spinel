# A block-taking builtin on a value that may be an Array or a program object whose class answers the name:
# the call is a dispatch whose default arm is the builtin's loop, and the block's tail is the block's own
# call, not the arm's. `e.hash` there may reach a program class's hash, so its answer is boxed; read under
# the arm it took the builtin's Integer, which the C compiler refused beside the hook arm the split made for
# a blank slate the element may be.
class Proxy < BasicObject
  def initialize(t)
    @t = t
  end
  def method_missing(n, *a, &b)
    @t.__send__(n, *a, &b)
  end
end
class Node
  def initialize(v)
    @v = v
  end
  def hash
    @v.hash
  end
end
class Bag
  def initialize
    @items = [1, 2]
  end
  def rindex(*a, &b)
    @items.rindex(*a, &b)
  end
  def chunk_while(*a, &b)
    @items.chunk_while(*a, &b)
  end
  def slice_when(*a, &b)
    @items.slice_when(*a, &b)
  end
  def slice_before(*a, &b)
    @items.slice_before(*a, &b)
  end
end
data = ARGV.empty? ? [1, "a", Node.new(2), Proxy.new(3), "a"] : Bag.new
h = "a".hash
puts data.rindex { |e| e.hash == h }
puts data.rindex { |e| e.hash != h }
puts data.chunk_while { |a, e| e.hash == h }.to_a.size
puts data.slice_when { |a, e| e.hash == h }.to_a.size
puts data.slice_before { |e| e.hash == h }.to_a.size
