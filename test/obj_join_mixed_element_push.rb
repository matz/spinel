# An Array of two subclasses of one class that also takes a value of
# another class or a builtin (one expression that answers either) holds
# each element as it is: a call on the elements runs each one's method.
class Coin
  def initialize(v) = @v = v
  def val = @v
end
class Gold < Coin; end
class Silver < Coin; end
class Other
  def val = 1
end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)

a = [mk(2), mk(3)]
a << (a.size > 1 ? Other.new : 7)
p a.map(&:val)

b = [mk(4), mk(5)]
b[2] = (b.size > 1 ? Other.new : "s")
p b.map(&:val)

c = [mk(6), mk(7)]
c << (c.size > 5 ? Other.new : 7)
begin
  p c.map(&:val)
rescue NoMethodError => e
  p e.message
end
