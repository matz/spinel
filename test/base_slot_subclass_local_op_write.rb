# `x op= v` on a local typed as a base class calls the operator of the class
# the object is, and takes back an object of a class below: the base
# class's operator was called directly, and its answer, typed as a
# subclass, was assigned to the local without a cast, which the C compiler
# rejected.
class Coin
  def -(o) = Silver.new
  def tag = "coin"
end

class Gold < Coin
  def -(o) = Gold.new
  def tag = "gold"
end

class Silver < Coin
  def tag = "silver"
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

w = mk(0)
w -= 1
p w.tag
v = mk(1)
v -= 1
p v.tag

class Note
  def +(o) = Rest.new
  def tag = "note"
end

class Rest < Note
  def tag = "rest"
end

class Beat < Note
end

#: (Integer) -> Note
def nt(i) = i.even? ? Beat.new : Rest.new

n = nt(0)
n += 1
p n.tag

# the local's value before a right-hand side that assigns it is the
# operator's receiver, also where a class below overrides the operator
class Tally
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = Tally.new(@n + o)
  def tag = "tally#{@n}"
end

class Wider < Tally
  def +(o) = Wider.new(@n + o * 10)
end

p Wider.new(1).tag
t = Tally.new(1)
t += (t = Tally.new(7); [1, 2].sum { |q| q * 2 })
puts t.tag
u = Tally.new(1)
u += begin
  u = Tally.new(50)
  Integer("zz")
rescue ArgumentError
  3
end
puts u.tag
