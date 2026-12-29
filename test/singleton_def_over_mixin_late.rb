# A def on one object of a name its class has from Enumerable or Comparable:
# until the def has run, the object answers the mixin's method, and the
# class's other objects always do.
class Bag
  include Enumerable

  def initialize(*items) = @items = items

  def each
    @items.each { |x| yield x }
    self
  end
end

class Sub < Bag; end

class Ver
  include Comparable
  attr_reader :n

  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end

module Loud
  def first = :loud
  def sort = [:loud]
end

def first_of(v) = v.first
def count_of(v) = v.count
def sort_of(v) = v.sort
def set_of(v) = v.to_set
def has(v) = v.include?(3)
def take2(v) = v.first(2)
def min_of(v) = v.min_by { |x| -x }
def group(v) = v.group_by { |x| x.odd? }
def mapped(v) = v.map { |x| x + 1 }

# a receiver known only at run time
o = Bag.new(3, 4)
p first_of(o), first_of([1])
def o.first = 9
p first_of(o), first_of([1]), first_of(Bag.new(5))

# a subclass's object, nil for an answer
s = Sub.new(1, 2)
p count_of(s), count_of([1])
def s.count = nil
p count_of(s), count_of(Sub.new(1)), count_of([1])

# arguments
a = Bag.new(4, 3)
p has(a), take2(a)
def a.include?(x) = x + 1
def a.first(n) = n
p has(a), take2(a), has([3]), take2([1, 2, 3])

# blocks, taken by name and by yield
b = Bag.new(3, 4)
p min_of(b), group(b), mapped(b)
def b.min_by(&blk) = blk.call(2)
def b.group_by = yield(3)
def b.map = [yield(0)]
p min_of(b), group(b), mapped(b)
p min_of(Bag.new(5, 6)), group([1]), mapped(Bag.new(1))

# the other ways to give an object a method
e = Bag.new(2, 1)
p first_of(e), sort_of(e)
e.extend(Loud)
p first_of(e), sort_of(e), sort_of([2, 1])
c = Bag.new(7)
p set_of(c)
class << c
  def to_set = :own
end
p set_of(c), set_of([1])
d = Bag.new(8)
p first_of(d)
d.define_singleton_method(:first) { :dsm }
p first_of(d)

# a receiver of a known class, in a loop and under a condition
w = Bag.new(3, 4)
3.times do |i|
  p w.first
  if i == 0
    def w.first = :w
  end
end
x = Bag.new(6)
if ARGV.empty?
  def x.first = :x
end
p x.first

# Comparable
v1 = Ver.new(1)
v2 = Ver.new(2)
p v1.clamp(v2, v2).n, v1 < v2, v1.between?(v1, v2)
def v1.<(other) = :less
def v1.between?(a, b) = :between
p v1 < v2, v2 < v1, v1.between?(v1, v2), v2.between?(v1, v2)

# the hidden method shows nowhere
p Bag.instance_methods(false), o.singleton_methods, Bag.instance_method(:first).owner
p o.methods.grep(/behind/), o.private_methods.grep(/behind/)
