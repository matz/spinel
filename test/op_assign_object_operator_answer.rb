# `b += 1` on an object holds what the class's own operator answers, which
# may be of another class.
class Box
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = n + o
  def -(o) = o > 5 ? "low" : Box.new(n - o)
  def *(o) = Box.new(n * o)
  def /(o) = nil
  def <<(o) = [n, o]
end

b = Box.new(1)
b += 1
p b
b += 2
p b

c = Box.new(9)
c -= 4
p c.n
c -= 6
p c

d = Box.new(3)
d *= 2
p d.n

e = Box.new(3)
e /= 2
p e

f = Box.new(3)
f <<= 4
p f

def plus(b, n)
  b += n
  b
end
p plus(Box.new(1), 1), plus(Box.new(2), 5)

g = Box.new(1)
[1, 2].each { |x| g += x }
p g

def give = yield(Box.new(1))
give { |b| b += 1; p b }
[Box.new(5)].each { |b| b += 1; p b }

# a subclass's operator, and one that answers a subclass
class Gold < Box
  def +(o) = "gold #{o}"
end
class Coin
  def +(o) = Silver.new
  def name = "coin"
end
class Silver < Coin
  def name = "silver"
end
h = Gold.new(1)
h += 1
p h
i = Coin.new
i += 1
p i.name
