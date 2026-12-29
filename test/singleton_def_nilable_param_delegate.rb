# A def on one object over its class's method: the call before the def hands
# its argument on, an Integer or Float that may be nil on either side.
class Bag
  def a(n) = n ? n + 1 : 0
  def b(n) = [n, "x"]
  def c(n) = n.nil? ? 1.5 : n
end
def ma(v) = v.a(2)
def mb(v) = v.b(2)
def mc(v) = v.c(2.5)
o = Bag.new
p ma(o), mb(o), mc(o), Bag.new.a(nil), Bag.new.c(nil), Bag.new.b("s"), Bag.new.b(nil)
def o.a(n) = n + 2
def o.b(n) = n
def o.c(n) = n
p ma(o), mb(o), mc(o), o.b(nil), o.c(nil)
