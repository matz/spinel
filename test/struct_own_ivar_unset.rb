# An ivar a Struct's own method sets is nil until then, also where its type has no nil of its own. The members have
# the values `new` gives them.
Point = Struct.new(:x, :on) do
  def mark
    @flag = true
    @rate = 1.5
    @name = :marked
  end
  def own = [@flag, @rate, @name, @flag.nil?]
end
pt = Point.new(1, false)
p pt.own, pt
pt.mark
p pt.own, pt
p Point.new.to_a

class Row < Struct.new(:k)
  def initialize(k)
    super
    @big = true if k > 1
    @seen = false
  end
  def own = [@big, @seen]
end
p Row.new(1).own, Row.new(2).own

# made before the class has an initialize of its own
class Late < Struct.new(:a)
  def flag = @flag
end
early = Late.new(1)
class Late
  def initialize(a)
    super
    @flag = true
  end
end
p early.flag, early.a, Late.new(2).flag

Fixed = Data.define(:n) do
  def flag = @flag
  def self.never(d) = d.instance_eval { @flag = true }
end
p Fixed.new(n: 1).flag
