# super into dup and clone from an Array or Hash subclass: the copy is of the
# class, with its instance variables

class A < Array
  attr_accessor :tag
  def dup
    c = super
    c.tag = "copy"
    c
  end
  def clone = super
end
class B < A
  def dup = super << 9
end
class H < Hash
  def dup = super.merge!({z: 1})
  def clone = super()
end
a = A.new([3, 1]); a.tag = "orig"
d = a.dup; d << 5
p a, d, d.class, d.tag, a.tag, a.clone.tag
p B.new([1]).dup, B.new([1]).dup.class
h = H.new; h[:a] = 2
p h.dup, h, h.dup.class, h.clone
