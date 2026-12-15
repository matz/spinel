# != on String and Hash subclass instances negates the content ==
class Plain < String; end
class Cmp < String; def <=>(o) = 1; end
class Named < String; def ==(o) = o.is_a?(String) && o.size == size; end
class Reg < Hash; end

a = Plain.new("a")
b = Plain.new("a")
c = Plain.new("b")
p a != b, a == b, a != c, a == c
p a != "a", "a" != a, a != "b", "b" != a
d = Cmp.new("a")
e = Cmp.new("a")
p d != e, d == e, d != "a", "a" != d
n = Named.new("xy")
p n != "zz", n == "zz", n != "z"

x = [a, "q", 1][0]
y = [b, "q", 1][0]
z = [c, "q", 1][0]
p x != y, x == y, x != z, x == z

h = { k: a, j: c }
p h[:k] != b, h[:k] != c, h[:j] != c
p [a] == [b], [a] != [b], [a] != [c]

def same?(l, r) = l != r
p same?(a, b), same?(a, c)
q = [a, b, c]
p q.uniq.size, q.count { |s| s != a }

r1 = Reg.new
r1[:x] = 1
r2 = Reg.new
r2[:x] = 1
r3 = Reg.new
p r1 != r2, r1 == r2, r1 != r3, r1 == r3
p r1 != { x: 1 }, { x: 1 } != r1, r1 != { x: 2 }
w1 = [r1, "q"][0]
w2 = [r2, "q"][0]
p w1 != w2, w1 == w2
