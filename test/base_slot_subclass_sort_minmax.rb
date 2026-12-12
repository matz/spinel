# sort, sort!, min and max of an Array whose elements are typed as a base
# class and hold objects of its subclasses box each element as the class it
# is: they were boxed with the base class's id, so the base's <=> raised
# "comparison of Coin with Coin failed", and one reading `class` saw every
# element as the base.
class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = @w <=> o.w
  def tag = "coin"
end

class Gold < Coin
  def tag = "gold"
end

class Silver < Coin
  def tag = "silver"
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)

arr = [mk(0), mk(1)]
p arr.max.tag
p arr.min.tag

class ByClass
  def <=>(o) = o.class.name <=> self.class.name
  def tag = "base"
end

class Left < ByClass
  def tag = "left"
end

class Right < ByClass
  def tag = "right"
end

#: (Integer) -> ByClass
def pick(i) = i.even? ? Left.new : Right.new

objs = [pick(0), pick(1), pick(2), ByClass.new]
p objs.max.tag
p objs.min.tag
p objs.sort.map(&:tag)
objs.sort!
p objs.map(&:tag)
