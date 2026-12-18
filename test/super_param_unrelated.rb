# A `super` keeps boxed only the parameters of methods it may reach: one
# of its name in its class or an ancestor. An `initialize` that supers into
# its own base (here an exception's) leaves the other classes'
# `initialize` and `via` parameters narrowed, and an `initialize` that
# supers with arguments of its own keeps its own parameter narrowed.
class W
  def initialize(n) = @n = n
  def n = @n
end
class Base
  def initialize(k) = @k = k
  def k = @k
end
class Sub < Base
  def initialize = super(1)
end
class MyErr < StandardError
  def initialize(m) = super("bad: #{m}")
end
class Keep < Base
  def initialize(xs)
    super(2)
    @xs = xs
  end
  def total = @xs.sum { |a| a.n } + k
end
class Bag
  def initialize(xs) = @xs = xs
  def total = @xs.sum { |a| a.n }
end
class Calc
  def via(xs) = xs.sum { |a| a.n }
end
class Twice < Calc
  def via(xs) = super * 2
end
class Other
  def via(xs) = xs.sum { |a| a.n } + 1
end
begin
  raise MyErr.new("x")
rescue MyErr => e
  puts e.message
end
puts Sub.new.k
puts Keep.new([W.new(3)]).total
puts Bag.new([W.new(2), W.new(3)]).total
puts Twice.new.via([W.new(4)])
puts Other.new.via([W.new(6)])
