# A subclass's `def push(x) = super` reaches its parent's method_missing,
# which hands the call on to an Integer Array with the splat and the &b.
# The program's push method of the subclass is not a method of the Array.
class Wrapper
  def initialize(items) = @items = items
  def method_missing(m, *a, &b) = @items.__send__(m, *a, &b)
  def respond_to_missing?(m, include_private) = true
  def items = @items
end

class Counted < Wrapper
  def push(x)
    @pushes = (@pushes || 0) + 1
    super
  end

  def concat_twice(x) = push(x) && push(x)
  def pushes = @pushes
end

c = Counted.new([1, 2])
c.push(3)
c.concat_twice(4)
p c.items
p c.pushes
