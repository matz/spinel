# `obj.extend(M)` of an object whose method gives it `class << self` accessors
# of its own leaves it those accessors.
module Named
  def x = 11
end
module Tagged
  def z = 22
end

class Holder
  def open_y
    class << self; attr_accessor :y; end
    self
  end
end

o = Holder.new
o.extend(Named)
o.open_y
o.y = 7
p o.y
p o.x

first = Holder.new
first.open_y
first.y = "seven"
first.extend(Named)
first.extend(Tagged)
p first.y
p first.x
p first.z
def first.w = 33
p first.w
p first.y
p first.is_a?(Named)
p first.class
p first.dup.class
[first, Holder.new].each { |q| p q.respond_to?(:y) }
