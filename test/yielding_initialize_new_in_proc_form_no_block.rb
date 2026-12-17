# A `new` given no block, inside a method that takes its block as a proc
# (a proc form, run here through a dispatch over two classes with `&blk`):
# the inlined initialize's `yield` and `block_given?` see no block, not the
# enclosing method's.
class Bag
  def initialize(xs)
    @xs = []
    xs.each { |x| @xs << (block_given? ? yield(x) : x) }
  end
  def xs = @xs
end

class A
  def run(x)
    b = Bag.new(x)
    c = Bag.new(x) { |e| e * 3 }
    yield [b.xs, c.xs]
  end
end

class B
  def run(x) = yield([:b])
end

p Bag.new([7]) { |e| e * 2 }.xs
blk = proc { |v| p v; :blk }
[A.new, B.new].each { |o| o.run([1, 2], &blk) }
