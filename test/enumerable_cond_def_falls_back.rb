# A def of an Enumerable method's name that the class body may not run (in a block, a loop, a branch or a method's
# body): where it has not run, a call reaches Enumerable's method.
class List
  include Enumerable
  def each
  end
  ARGV.each { def include?(a) = -0.0 }
  def has(x) = include?(x)
end
list = List.new
p list.include?(2), list.member?(1), list.has(5)

class E
  include Enumerable
  def each
    yield 1
    while ARGV.size > 99 do def map = :own; break end
    yield 2
  end
  def a = self.map { |x| x + 1 }
end
p E.new.a

class C
  include Enumerable
  def each; yield 1; end
  ARGV.each { def first = :own }
end
p C.new.first

class D
  include Enumerable
  def each; yield 1; end
  if ARGV.size > 5
    def include?(x) = :own
  end
end
p D.new.include?(1)

class T
  include Enumerable
  def each; yield 3; end
  ARGV.each { def min = :own }
  if ARGV.size > 4
    def max = :own
  end
end
p T.new.min, T.new.max

# (an earlier def of the name the body runs, and a later one in #each's body: the earlier one until #each has run)
class B3
  include Enumerable
  def map = :v1
  def each
    yield 1
    def map = :own
  end
  def a = map { |x| x + 1 }
end
b = B3.new
p b.a
b.each { }
p b.a

class L
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
  ARGV.each { def map = :own }
  [1].each { def sum(*a) = super + 100 }
  ARGV.each { def count(*) = :own }
  ARGV.each { def inject(*) = :own }
  ARGV.each { def sort_by(*) = :own }
  ARGV.each { def each_slice(*) = :own }
  ARGV.each { def find(*) = :own }
  ARGV.each { def to_a(*) = :own }
end
class Sub < L
end
l = L.new
p l.map { |x| x * 2 }
p l.sum, l.sum(10)
p Sub.new.map { |x| x + 1 }, Sub.new.sum
p l.count, l.count(1), l.count { |x| x > 1 }
p l.inject(:+), l.inject(10) { |s, x| s + x }
pr = proc { |x| x * 10 }
p l.map(&pr), l.sort_by(&:-@)
l.each_slice(2) { |a| p a }
p l.find { |x| x < 3 }, l.to_a
class L
  def count(*) = :late
end
p l.count, Sub.new.count
