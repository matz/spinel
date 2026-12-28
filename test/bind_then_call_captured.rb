# A method taken with instance_method and called through `bind(self).call` in
# the block of the method that replaces it.
class Calc
  def add(x) = x + 1
  orig = instance_method(:add)
  define_method(:add) { |x| orig.bind(self).call(x) * 2 }
end
p Calc.new.add(3)

# with keywords, a splat and a block handed on
class Row
  def cells(x, sep: 1) = [x, sep, block_given? ? yield : nil]
  plain = instance_method(:cells)
  define_method(:cells) { |*a, **o, &b| plain.bind(self).call(*a, **o, &b) + [:end] }
end
p Row.new.cells(3)
p Row.new.cells(3, sep: 5) { 9 }

# `.()` and `[]`, under another name, and bound to another object
class Pair
  attr_reader :n
  def initialize(n) = @n = n
  def plus(x) = @n + x
  base = instance_method(:plus)
  define_method(:twice) { |x| base.bind(self).(x) + base.bind(self)[x] }
  define_method(:other) { |o, x| base.bind(o).call(x) }
end
p Pair.new(1).twice(10), Pair.new(1).other(Pair.new(5), 10)

# the arguments run after the object bound, once each
class Order
  def join(a, b) = [a, b]
  held = instance_method(:join)
  define_method(:join) do |a, b|
    held.bind((puts "self"; self)).call((puts "a"; a), (puts "b"; b))
  end
end
p Order.new.join(1, 2)

# an object of another class
class Other; end
class Strict
  def go = 1
  kept = instance_method(:go)
  define_method(:go_on) { |o| kept.bind(o).call }
end
p Strict.new.go_on(Strict.new)
begin
  Strict.new.go_on(Other.new)
rescue TypeError => e
  puts e.message
end
