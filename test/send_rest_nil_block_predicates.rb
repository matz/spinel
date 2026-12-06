# A send that hands on a method's `*a` and `&b`, where the caller gives no
# block, runs any?, all? and none? on a boxed receiver by each item's
# truthiness, as a blockless call does.
def f(o, m, *a, &b) = o.__send__(m, *a, &b)
p f([4, 1, 3], :any?), f([nil, false], :any?), f([4, nil], :all?), f([4, 3], :all?)
p f([nil, false], :none?), f([nil, 1], :none?), f({ a: 1 }, :size)

class W
  def initialize(o) = @o = o
  def method_missing(m, *args, &block) = @o.__send__(m, *args, &block)
end
p W.new([4, 1, 3]).any?, W.new([nil]).any?, W.new([nil, 2]).all?, W.new([nil]).none?
p W.new({ a: 1 }).any?, W.new({}).any?
p W.new([4, 1, 3]).any? { |x| x > 3 }, W.new([4, 1, 3]).all? { |x| x > 0 }

# The same send site reaching count with a block, for an Array and through
# a method_missing that forwards to one.
class MM
  def initialize(x) = @x = x
  def method_missing(n, *a, &b) = @x.__send__(n, *a, &b)
  def respond_to_missing?(*) = true
end
def s(o, n, *a, &b) = o.send(n, *a, &b)
p s([4, 1, 3], :count) { |x| x > 2 }, s(MM.new([4, 1, 3]), :count) { |x| x > 2 }
p s([4, 1, 3], :any?), s([nil], :any?), s([4, 1], :all?) { |x| x > 3 }

# A generator that the walk leaves at its first decisive item runs its
# ensure before the call returns.
def gen = Enumerator.new { |y| begin; y << 1; y << nil; ensure; puts "ensure"; end }
p f(gen, :any?), f(gen, :all?), f(gen, :none?)
p f(gen, :any?) { |x| x == 1 }, f(gen, :all?) { |x| x }, f(gen, :none?) { |x| x }
