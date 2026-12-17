# Struct#hash of a struct that holds itself: the typed receiver's hash
# marks it as the boxed one's does, so equal structs hash alike.
def id(v) = v
id("x")
S = Struct.new(:a)
s = S.new
s.a = s
t = id(S.new)
t.a = t
p [s == t, s.hash == t.hash, t.hash == t.hash]
P = Struct.new(:x, :y)
q = P.new(1, "b")
r = id(P.new(1, "b"))
p q.hash == r.hash, q.eql?(r)
h = { q => :found }
p h[r], h[P.new(1, "b")]
m = S.new
n = S.new(m)
m.a = n
k = id(S.new)
l = S.new(k)
k.a = l
p m == k, m.hash == k.hash
p [s].hash == [t].hash
# a member that holds a recursive struct is cut as a whole where the repeat
# is met, as CRuby's rb_exec_recursive_outer cuts it
Car = Struct.new(:make, :model)
car = Car.new("Honda", "Accord")
similar = Car.new("Honda", "Accord")
car.make = car
similar.make = car
p car.hash == similar.hash
bc = id(Car.new("Honda", "Accord"))
bs = id(Car.new("Honda", "Accord"))
bc.make = bc
bs.make = bc
p bc.hash == bs.hash, bc.hash == car.hash, bs.hash == similar.hash
