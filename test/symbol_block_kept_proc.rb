# A Symbol passed as the block of a method that keeps its block as a Proc, or
# passes it values in more than one way, is the Symbol's proc.
def tested(x, y, &b) = b ? b.call(x, y) : :none
def given(&b) = [block_given?, b.nil?, b.class]
def kind(&b) = [b.lambda?, b.arity]
def two(x, y, &b)
  return :none unless b
  y ? b.call(x, y) : b.call(x)
end
def fold(list, &b) = list.inject(&b)
def spread(*a, &b) = b ? b.call(*a) : :none

class Cell
  attr_accessor :value
end

class Base
  def run(x, y) = block_given? ? yield(x, y) : :none
end
class Child < Base
  def run(x, y, &b) = super
  def plus(x, y) = tested(x, y, &:+)
  def self.make(x, y, &b) = b && b.call(x, y)
end
class Other
  def run(x, y) = :other
end

def report
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

op = ARGV.empty? ? :- : :+
name = ARGV.empty? ? :gcd : :lcm

p tested(3, 4, &:+), tested(3, 4, &:<), tested([1], 2, &:<<), tested([5, 6], 1, &:[]), tested("a", "b", &:+)
p tested(12, 18, &:gcd), tested(3, 4, &op), tested(12, 18, &name), tested(3, 4)
c = Cell.new
p tested(c, 7, &:value=), c.value
p given(&:+), given(&:upcase), given(&op), given
p kind(&:+), kind(&:upcase), kind(&op)
p two(5, 3, &:-), two(12, 18, &:gcd), two("a", nil, &:upcase), two(5, 3, &op)
p fold([3, 4], &:*), fold([12, 18], &:gcd), fold([12, 18], &name)
p spread(3, 4, &:+), spread("a", &:upcase)
p Child.new.run(3, 4, &:+), Child.new.plus(3, 4), Child.make(3, 4, &:*)
p [Child.new, Other.new].map { |o| o.run(3, 4, &:+) }
p [Child.new, Other.new].map { |o| o.run(12, 18, &:gcd) }

# the values the method passes have to fit the operator
def packed(x, y) = yield([x, y])
def one(x) = yield(x)
def three(x, y, &b) = b ? b.call(x, y, 5) : :none
report { packed(3, 4, &:+) }
report { one(3, &:+) }
report { three(3, 4, &:+) }
report { two(3, nil, &:+) }

# two calls whose Symbols give values of different types, or none
def paired(*r, &b) = r.each_with_object(2).map(&b)
report { paired(3, 4, &:nil?) }
report { paired(5, &:zork) }
report { paired(3, 4) { |*r| r.length == 2 ? r[0] > r[1] : raise(ArgumentError) } }
report { paired(5) { |*r| r.length == 2 ? r[0].zork(r[1]) : raise(ArgumentError) } }

# the program's own [] and []= take as many values as are yielded
class Grid
  def [](a, b = 0, c = 0) = "at #{a} #{b} #{c}"
  def []=(a, b, c = 0, d = 0)
    puts "set #{a} #{b} #{c} #{d}"
  end
end
def four(r, &b)
  return nil unless b
  p yield(r, 1, 2, 3)
end
def five(r, &b)
  return nil unless b
  yield(r, 1, 2, 3, 4)
end
four(Grid.new, &:[])
five(Grid.new, &:[]=)
