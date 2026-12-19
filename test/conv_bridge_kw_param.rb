# A conversion method that takes only optional keywords, or a **rest of
# them: CRuby calls it with none, so each keyword takes its default and
# the rest is empty.

class Tc
  def to_c(y = 2, z: 3) = Complex(y, z)
end

class Tn
  def to_int(z: 4) = z + 1
end

class Ts
  def to_str(a: "x", **o) = a + o.size.to_s
end

class Tf
  def to_f(k: 1.5) = k
end

class Th
  def to_hash(k: 1) = { a: k }
end

class Tr
  def to_r(k: 3) = Rational(k, 4)
end

class Ti
  def to_i(**o) = 7 + o.size
end

def kw(**h) = h

p Complex(Tc.new)
p Complex([Tc.new, 1][0])
p [1, 2, 3, 4, 5, 6][Tn.new]
p Integer([Tn.new, 1][0])
p "s" + Ts.new
p "t" + [Ts.new, 1][0]
p Float(Tf.new)
p Float([Tf.new, 1][0])
p kw(**Th.new)
p kw(**[Th.new, 1][0])
p Rational(Tr.new)
p Rational([Tr.new, 1][0])
p Integer([Ti.new, 1][0])
