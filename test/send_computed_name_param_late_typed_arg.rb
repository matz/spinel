# A send by a computed name on a parameter that one call hands an object
# of another class, through a value the fixpoint types late.
def id(v) = v
id("s")
class G
  def m0 = 0
  def m1(x) = x + 1
end
class O
  def hello = "o"
end
def call(r, name) = r.public_send(name.to_sym)
def call2(r, name, a) = r.send(name, a)
g = id(G.new)
p call(g, ["m", "0"].join)
p call(O.new, "hel" + "lo")
p call2(g, "m" + "1", 4)
p call2(O.new, :hello.to_s + "", 1) rescue p $!.class
p call(id("abc"), "si" + "ze")
