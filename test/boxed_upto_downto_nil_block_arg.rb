# upto and downto on a boxed receiver, handed the method's &b: where the
# method was given no block, the call is the blockless one (an Enumerator).
def id(v) = v
id("s")
def u(n, &b) = id(n).upto(5, &b)
def d(n, &b) = id(n).downto(1, &b)
e = u(3)
p e.class, e.to_a
p u(4) { |i| i }
f = d(3)
p f.class, f.to_a
acc = []
p d(3) { |i| acc << i * 10 }
p acc
p u("a") { |s| s }.class rescue p $!.class
g = u(1)
p g.size, g.next
p id("a").upto("c").to_a
def s(x, &b) = id(x).upto("c", &b)
p s("a").to_a
r = []
s("a") { |v| r << v }
p r
