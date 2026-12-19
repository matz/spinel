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

# A `new` that supers runs Class#new, which hands its arguments to the first
# initialize up the receiver's chain. That initialize stops it: the
# ancestor's above keeps its narrowing where the stop is sure to be in
# effect before the `new` can run.
class Pin
  def initialize(x) = @x = x
  def x = @x
end
class Root1
  def initialize(xs) = @rx = xs
  def rs = @rx.map { |q| q.x }.sum
end
class Leaf1 < Root1
  def self.new(xs) = super(xs.dup)
  def initialize(xs) = @lx = xs
  def ls = @lx.size
end
class Root3
  def initialize(xs) = @rx = xs
  def rs = @rx.map { |q| q.x }.sum
end
class Leaf3 < Root3
  def initialize(xs) = @lx = xs
  def self.new(xs) = super(xs.dup)
  def ls = @lx.size
end
class Root4
  def initialize(xs) = @rx = xs
  def rs = @rx.map { |q| q.x }.sum
end
class Leaf4 < Root4
  class << self
    def new(xs) = super(xs.dup)
  end
  def initialize(xs) = @lx = xs
  def ls = @lx.size
end
class Root5
  def initialize(xs) = @rx = xs
  def rs = @rx.map { |q| q.x }.sum
end
class Leaf5 < Root5
  def self.new(xs) = super(xs.dup)
  attr_reader :lx
  private
  def initialize(xs) = @lx = xs
end
puts Root1.new([Pin.new(1), Pin.new(2)]).rs + Leaf1.new([Pin.new(3)]).ls
puts Root3.new([Pin.new(4)]).rs + Leaf3.new([Pin.new(5)]).ls
puts Root4.new([Pin.new(6)]).rs + Leaf4.new([Pin.new(7)]).ls
puts Root5.new([Pin.new(8)]).rs + Leaf5.new([Pin.new(9)]).lx.size
# A class-method super under an alias of `new` runs Class#new as well, so
# it reaches initialize: AlLeaf's stays boxed (the factory is not called
# here).
class AlBase
  class << self
    alias build new
  end
end
class AlMaker < AlBase
  def self.build(xs) = super(xs + [Other.new])
end
class AlLeaf < AlMaker
  def initialize(xs) = @xs = xs
  def size = @xs.size
end
puts AlLeaf.new([Pin.new(1)]).size
