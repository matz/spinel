# spinel: int64
# With --int-overflow=promote an ivar written an argument plus a Bignum is boxed in the class whose method writes it. The copies its
# subclasses and ancestors hold are boxed with it.
class Base
  attr_reader :w
  def w=(n)
    @w = n + 18446744073709551616
  end
end
class Sub < Base; end
class SubSub < Sub
  def twice = w * 2
end
s = Sub.new
s.w = 1
t = SubSub.new
t.w = -1
b = Base.new
b.w = 5
p s.w, t.w, t.twice, b.w, Sub.new.w

# a method of the subclass writes the ivar the base class reads
class Reader
  def initialize = @v = 0
  def v = @v
end
class Writer < Reader
  def add(n) = @v = n + 36893488147419103232
end
x = Writer.new
p x.v
x.add(3)
p x.v, x.v - 36893488147419103232, Reader.new.v

# fields of the subclass stand after the inherited one
class Two < Base
  attr_accessor :name, :rate
  def initialize(name)
    @name = name
    @rate = 1.5
  end
end
y = Two.new("two")
y.w = 7
p y.name, y.rate, y.w
y.rate += 1
p [y.w, y.name, y.rate]
