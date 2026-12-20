# a block run with instance_eval in a method that also calls itself: the
# block's last instance variable write is its value, and the ivars it reads
# are the receiver's

class Counter
  def initialize
    @n = 0
    @s = "a"
    @f = 1.5
  end
  def get = [@n, @s, @f, @m]
  def with(&block)
    with() if ARGV.size > 99
    instance_eval(&block)
  end
end

c = Counter.new
c.with do
  @n = @n + 3
end
p c.get
x = c.with { @n = @n * 2 }
y = c.with { @s = @s + "b" }
z = c.with { @f = @f + 1 }
w = c.with { @m = nil }
v = c.with { @m = @n > 5 ? 1 : nil }
p x, y, z, w, v, c.get

class Box
  def initialize = @items = []
  def items = @items
  def run(&b)
    run() if ARGV.size > 99
    instance_eval(&b)
  end
end
bx = Box.new
r = bx.run { @items = @items + [1] }
p r, bx.items

