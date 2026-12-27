# The value of a write through a `class << self` accessor whose slot holds a
# String that is shared, used where the bytes or the String go.
class Base
  class << self
    attr_accessor :zd, :i, :a, :m, :f, :n, :sg, :q
  end
  def self.raw = [@zd, @i, @a, @m, @f, @n, @q]
end
class Own < Base; end
u = (Base.zd = "CET")
p u
u << "x" rescue p $!.class
v = (Base.i = 1)
p v + 1
w = (Base.a = [1, 2])
w << 3
p Base.a
Base.m = "s"
x = (Base.m = 3)
p x + 1
y = (Base.f = 1.5)
p y * 2
Base.n = 3
z = (Base.n = nil)
p z
s = +"abc"
t = (Base.zd = s)
t << "d"
p s, Base.zd
p((Own.zd = "z") + "y")
puts "#{Own.zd = "in"}"
def ret = Own.zd = "r"
p ret.upcase
Own.q ||= "orw"
p Own.q
b = Own.q = "chain"
p b, Own.raw, Base.raw
h = { k: (Base.zd = "h") }
p h
r = [(Base.zd = "e")]
p r
c = true ? (Base.zd = "t") : "no"
p c
