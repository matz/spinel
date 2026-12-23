# A class's own `def self.<` answers for the class as a call's value or a
# parenthesized expression's, as it does for the constant.
class Foo
  def self.<(o) = o > 3
  def self.<=(o) = o >= 3
end
def g = Foo
p(g < 7)
p(g < 2)
p(g <= 3)
k = Foo
p((1; k) < 7)
p g.<(7)
p g.send(:<, 7)
def h = Integer
p(h < Numeric)
p(h <= String)
