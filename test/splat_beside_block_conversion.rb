# A lone splat's #to_a runs ahead of the block argument's #to_proc, and an Array is passed as it is
class Conv
  def initialize(&b) = @b = b
  def to_proc = (@b.call; proc { |z| z })
end
class T
  def one(*a) = a + [yield(3)]
  def two(x = 0, *a) = [x, a, yield(3)]
end
class L
  def to_a = (puts "to_a"; [8, 9])
end
def f = (puts "f"; [1, 2])

log = Conv.new { puts "to_proc" }
[[1, 2], L.new, 5, nil, { a: 1 }, 1..3].each do |v|
  p T.new.one(*v, &log), T.new.two(*v, &log), T.new.send([:one][0], *v, &log)
end
p T.new.one(*f, &log), T.new.send([:two][0], *f, &log)
a = [1, 2]
b = [a, 7][0]
more = Conv.new { a << 3 }
p T.new.one(*b, &more), T.new.send([:one][0], *b, &more), T.new.one(*b, 0, &more), T.new.send([:one][0], *a, &more)
