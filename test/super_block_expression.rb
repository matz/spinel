# spinel: gc-stress
# `super(..., &expr)` in a parent that yields: the parent's body stands in the
# call's place, and the proc of expr belongs to nothing else. It is made once,
# before the parent's body runs (each yield made it again), and stays rooted
# until the body ends (the first allocation in the body freed it).
class A
  def three(a) = [yield(a), yield(a), yield(a)]
  def two = [yield(1), yield(2)]
  def loop3 = 3.times { |i| yield(i) }
  def default(a, b = yield(0)) = [yield(a), b, block_given?]
  def given(a) = [yield(a), yield(a)]
  def self.made(a) = [yield(a.to_s), yield(a.to_s * 2)]
end
class B < A
  def three(a) = super(a, &pick)
  def two = super(&method(:rest))
  def loop3 = super(&(puts "expr"; method(:show)))
  def default(a) = super((puts "arg"; a), &named(:q))
  def given(a) = super((puts "arg"; a), &(a > 5 ? nil : named(:q)))
  def self.made(a) = super(a, &lambda { |s| [s, a.to_s] })
  def pick = (puts "pick"; method(:q))
  def named(name) = (puts "block"; method(name))
  def q(a) = [:q, a, 4.to_s]
  def rest(*all) = [all, 4.to_s]
  def show(a) = p(a)
end
b = B.new
p b.three(1)
p b.two
b.loop3
p b.default(1)
p b.given(1)
begin
  p b.given(7)
rescue LocalJumpError => e
  p e.class
end
p B.made(7)

class Reader
  def read(x) = [x, yield(x), yield(x)]
end
class Child < Reader
  def initialize = @x = 1
  def pick = (@x = 9; method(:double))
  def double(n) = n * 2
  def read(x) = super(@x, &pick)
end
p Child.new.read(3)

# `defined?` runs no operand: it answers for the bare `super`
class NoPick
  def run = 1
end
class Ask < NoPick
  def pick = (puts "pick"; method(:puts))
  def run = defined?(super(&pick))
  def gone = (super(&pick) if defined?(super(&pick)))
end
p Ask.new.run, Ask.new.gone

# an argument which assigns what the block operand reads runs first
class Named
  def initialize(n) = @n = n
  def say(x) = "#{@n}#{x}"
end
class Once
  def run(a) = [a.class, yield(1)]
end
class Swap < Once
  def initialize = @target = Named.new("old")
  def run = super((@target = Named.new("new")), &@target.method(:say))
end
p Swap.new.run

# a module's method, its arguments acting: the block operand runs once, after them
module Picks
  def run(a) = super(*a, &pick)
  def keyed(h) = super(**h, &pick)
  def pick = (puts "pick"; method(:q))
  def q(a) = [:q, a]
end
class Twice
  def run(a) = [yield(a), yield(a)]
  def keyed(k:) = [yield(k), yield(k)]
end
class Picked < Twice
  include Picks
end
class Spread
  def to_a = (puts "to_a"; [1])
  def to_hash = (puts "to_hash"; { k: 2 })
end
p Picked.new.run(Spread.new)
p Picked.new.keyed(Spread.new)

# under `defined?` the super is asked about, in parentheses too, and its operands do not run
module Asks
  def run(a) = [defined?(super(a.to_a, &pick)), defined?((super(a.to_a, &pick))), defined?(((super(a.to_a, &pick))))]
  def gone(a) = [defined?(super(a.to_a, &pick)), defined?((super(a.to_a, &pick)))]
  def pick = (puts "pick"; method(:p))
end
class Asked < Twice
  include Asks
end
class Below < Twice
  def run(a) = defined?((super(a.to_a, &pick)))
  def pick = (puts "pick"; method(:p))
end
p Asked.new.run(Spread.new), Asked.new.gone(Spread.new), Below.new.run(Spread.new)
