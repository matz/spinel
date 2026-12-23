# A Struct instance given a singleton method is still an instance of its
# Struct class to ==, eql? and Hash lookup: CRuby compares the class Ruby
# sees, which hides the singleton class, so it equals a plain sibling with
# the same members, and finds it as a Hash key.
S = Struct.new(:x)
a = S.new(7); b = S.new(7); c = S.new(8)
def a.extra; :extra; end
p a.extra, a == b, b == a, a != b, a == c, c == a
p a.eql?(b), b.eql?(a), a.eql?(c), a.hash == b.hash
p({ a => 1 }[b], { b => 2 }[a], { a => 1 }[c])
p [a, b, c].uniq.size, [b, c].include?(a), [a].include?(b), [a, b].index(b)
h = { b => :b }
h[a] = :a
p h.size, h[b]

# two instances each with a singleton method of its own
d = S.new(7)
def d.other; :other; end
p a == d, a.eql?(d), { a => 1 }[d], [a, d].uniq.size

# a subclass's instance is of another class
class T < S; end
t = T.new(7)
p a == t, t == a, t.eql?(a), { a => 1 }[t]

# a Struct class's own == still decides
U = Struct.new(:x) do
  def ==(o); x.to_s == o.x.to_s; end
end
u1 = U.new(1); u2 = U.new("1")
def u1.extra; :extra; end
p u1 == u2, u2 == u1, [u1, u2].uniq.size

# the members compared are the Struct's: a singleton method's own ivar is
# not one of them
e = S.new(7)
def e.remember; @seen = true; end
e.remember
p e == b, b == e, e.eql?(b), { b => 1 }[e]

# an object of a plain class keeps identity, singleton method or not
class Plain; def initialize(v); @v = v; end; end
p1 = Plain.new(1); p2 = Plain.new(1)
def p1.extra; :extra; end
p p1 == p2, p1.eql?(p2), p1 == p1, p1.eql?(p1), { p1 => 1 }[p2], { p1 => 1 }[p1]

# a singleton eql? of its own decides ahead of the members, where the
# instance is the receiver
q1 = S.new(7); q2 = S.new(7)
def q1.eql?(o); false; end
p q1.eql?(q2), [q1].eql?([q2]), q2.eql?(q1), [q2].eql?([q1])

# so does a singleton == of its own; the plain sibling's == is the members
r1 = S.new(3); r2 = S.new(3)
def r1.==(o); false; end
p r1 == r2, [r1] == [r2], r2 == r1, [r2] == [r1], [r2].include?(r1)

# a singleton hash of its own is the one a Hash asks for, on a plain class
# too: a sibling hashing by its members does not find the key
class Keyed
  attr_reader :v
  def initialize(v); @v = v; end
  def eql?(o); o.is_a?(Keyed) && v == o.v; end
  def hash; v.hash; end
end
k1 = Keyed.new(1); k2 = Keyed.new(1)
def k1.hash; 999; end
p k1.hash, { k1 => 1 }[k2], { k2 => 1 }[k1], { k1 => 1 }[k1]

# a plain class's own eql?, with no hash of its own, decides for Array#eql?
# whether or not one operand has a singleton method; it takes the other
# operand as its class
class Keyless
  attr_reader :v
  def initialize(v); @v = v; end
  def eql?(o); o.is_a?(Keyless) && v == o.v; end
end
e1 = Keyless.new(1); e2 = Keyless.new(1)
def e1.extra; :extra; end
p e1.eql?(e2), [e1, nil].eql?([e2, nil]), e2.eql?(e1), [e2].eql?([e1])
e3 = Keyless.new(2); e4 = Keyless.new(2)
p e3.eql?(e4), [e3].eql?([e4]), [e3].eql?([Keyless.new(3)])

# a singleton != of the instance's own decides !=
n1 = S.new(1); n2 = S.new(1)
def n1.!=(o); true; end
p n1 != n2, n2 != n1, n1 == n2, [n1] != [n2]

# a singleton hash with no singleton eql?: Struct#eql? still compares the
# members, and the Hash asks the singleton hash
h1 = S.new(1); h2 = S.new(1)
def h1.hash; 12345; end
p h1.eql?(h2), h2.eql?(h1), [h1].eql?([h2]), [h2].eql?([h1]), h1 == h2, [h1, h2].uniq.size, { h1 => 1 }[h2], { h2 => 1 }[h1], { h1 => 1 }[h1]
