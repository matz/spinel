# A method of a module included at the top level runs on any object, main too:
# the instance variables among a multiple assignment's targets are that
# object's, in a method that yields too, and in a reopened Object's.
module Pair
  def pair
    @a, @b = yield, 2
    :ok
  end

  def nest(v)
    (@a, l), *@r = v, 3, 4
    [l, @r]
  end
end

include Pair
p pair { 1 }, @a, @b
class Box
  attr_reader :a, :b, :r
end
b = Box.new
p b.pair { :x }, b.a, b.b, @a
p b.nest([5, 6]), b.a, b.r
class Object
  def first_of(x) = (@f, = *x)
end
p first_of([8, 9]), @f
