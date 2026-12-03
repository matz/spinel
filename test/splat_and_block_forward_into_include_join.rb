# A method forwarding its *rest and its &block (or a block written at the
# call) to include? or join, readers that leave a block unused: one arm
# per length, the block on each, and the count error past the arity.
def fwd_inc(t, *a, &b) = t.include?(*a, &b)
def fwd_join(t, *a, &b) = t.join(*a, &b)

p fwd_inc([1, 2, 3], 2)
p fwd_inc([1, 2, 3], 5)
p fwd_inc([1, 2, 3], 3) { |x| x > 9 }
p fwd_inc("hello", "ell")
p fwd_inc({ a: 1 }, :a)
p fwd_inc(1..4, 3)
p fwd_join([1, 2, 3], "-")
p fwd_join([1, 2, 3])
p fwd_join(["a", "b"], ", ") { |x| x }
begin
  fwd_inc([1], 1, 2)
rescue ArgumentError => e
  p e.message
end
begin
  fwd_inc([1])
rescue ArgumentError => e
  p e.message
end
begin
  fwd_join([1], ",", 2)
rescue ArgumentError => e
  p e.message
end

o = [1, 2]
o = "12" if ARGV.size > 99
p fwd_inc(o, 2)

def lit_inc(t, *a) = t.include?(*a) { |x| x }
def lit_join(t, *a) = t.join(*a) { |x| x }
p lit_inc([4, 5], 5)
p lit_join([4, 5], "+")
class Bag
  def initialize(*xs) = @xs = xs
  def include?(x, &b) = b ? @xs.any? { |y| b.call(y) == x } : @xs.include?(x)
  def join(sep = "", &b) = (b ? @xs.map(&b) : @xs).join(sep)
end

bag = Bag.new(1, 2, 3)
p fwd_inc(bag, 4) { |x| x * 2 }
p fwd_inc(bag, 4)
p fwd_join(bag, "/") { |x| x * 10 }
p fwd_join(bag)
p fwd_inc([1, 2], 2) { |x| x * 2 }

k = 10
def lit_own(t, *a, k) = t.include?(*a) { |x| x * k }
p lit_own(bag, 20, k)
p lit_own([1, 2], 2, k)
