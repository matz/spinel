# An ivar a lambda or a proc called in initialize assigns is kept, also
# for a small class with only readers.
class Vec
  attr_reader :x, :y
  def initialize(x, y)
    @x = x
    -> { @y = y }.call
  end
end
v = Vec.new(3, 4)
p [v.x, v.y]

class Pv
  attr_reader :a, :b
  def initialize(a)
    @a = a
    proc { @b = a * 2 }.call
    yield self if block_given?
  end
end
Pv.new(5) { |o| p o.b }

class Lv
  attr_reader :u
  def initialize
    l = lambda { @u = 7 }
    l.()
  end
end
p Lv.new.u
