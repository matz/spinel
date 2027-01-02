# A Rational or Complex has the method of Numeric until the def in its own class runs, and a default argument
# of a Numeric method reads self.
class Numeric
  def kind = :numeric
  def scale(x = 1, k: 3) = [x, k]
  def add(a, *r) = [:numeric, a, r, self]
end

def ask
  p [3r, 2i, 7, 2.5].map { |v| [v.kind, v.scale, v.scale(k: 5), v.add(1, 2)] }
  p 3r.kind, 2i.kind, 3r.scale, 3r.scale(8), 3r.public_send(:kind), [3r, 2i].map(&:kind)
  p [3r, 2i, 7, nil].map { |v| v.respond_to?(:scale) }, 3r.respond_to?(:scale)
end

ask
class Rational
  def kind = :rational
  def scale(x = 2, k: x + 1) = [:rational, x, k]
  def add(a, *r) = [:rational, a, r, numerator]
end
ask
class Complex
  def kind = [:complex, real]
end
ask

class Numeric
  def near(o = self + 1) = o
  def me(a = self, k: self.class) = [a, k]
end
p 1.near, 2.5.near, 3r.near, 2i.near, (10**20).near, 7.near(3)
p [1, 2.5, 3r, 2i, 10**20].map { |v| [v.near, v.me] }
