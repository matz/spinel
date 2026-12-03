# A method handed both a plain Array and an object whose class defines
# map!, collect!, sort or sort! itself (a class that is no Array): the
# Array runs the builtin with the block, the object its own method, and
# the call answers either value.

class Box
  def initialize(v) = @v = v
  def map!(&blk) = Box.new(blk.call(@v))
  def collect!(&blk) = :box_collect
  def sort(&blk) = "box sort #{blk.call(2, 1)}"
  def sort!(&blk) = [:box_sort_bang]
  def inspect = "#<Box #{@v}>"
end

def m(v) = v.map! { |x| x * 10 }
def c(v) = v.collect! { |x| x + 1 }
def s(v) = v.sort { |a, b| b <=> a }
def sb(v) = v.sort! { |a, b| b <=> a }
def dropped(v)
  v.map! { |x| x * 2 }
  v
end

a = [3, 1, 2]
p m(a)
p a
p m(Box.new(4))
p c([7, 8])
p c(Box.new(1))
p s([5, 9, 1])
p s(%w[x z y])
p s({b: 1, a: 2})
p s(1..4)
p s(Box.new(0))
b = [2, 8, 4]
p sb(b)
p b
p sb(Box.new(0))
p dropped([1, 2])
p dropped(Box.new(5))
p((m([1, 2].freeze) rescue $!.class))
p((sb([1, 2].freeze) rescue $!.class))
begin
  m(5)
rescue NoMethodError => e
  puts e.message
end
begin
  sb({a: 1})
rescue NoMethodError => e
  puts e.message
end

# a class whose methods answer a Symbol: the call is no Array
class Foo
  def map!(&blk) = :foo
  def sort(&blk) = :foo_sort
end

def b1(v) = v.map! { |x| x }
def b2(v) = v.sort { |x, y| y <=> x }

p b1([3, 1, 2])
p b2([3, 1, 2])
p b1(Foo.new)
p b2(Foo.new)
