# method(:!), method(:===) and method(:!~) where the program defines the
# operator: the Method is the program's, with its parameters.
class Integer
  def !(x = nil)
    x
  end
end

class Range
  def ===(a, b = 2)
    [a, b]
  end
end

p [7].map(&6.method(:!))
m = 6.method(:!)
p m.arity, m.owner, m.call, m.call(3)
n = (1..2).method(:===)
p n.arity, n.call(1), n.call(1, 3)
