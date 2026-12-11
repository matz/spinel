# Attribute writes through a boxed receiver (two classes share the writer):
# a value of a kind neither slot is typed for is kept as written, read back
# through the receiver and through the object.
class A
  attr_accessor :f
end
class B
  attr_accessor :f
  def initialize = @f = {"k" => 1}
end
o = [B.new, 1][0]
o.f = Hash.new([1])[:a]
p o.f

class C
  attr_accessor :g
end
class D
  attr_accessor :g
  def initialize = @g = 1
end
o = [D.new, 1][0]
o.g = C.new
p o.g.class

class E
  attr_accessor :h
end
class F
  attr_accessor :h
  def initialize = @h = "s"
end
f = F.new
o = [f, 1][0]
o.h = Hash.new([1])[:a]
p o.h, f.h
