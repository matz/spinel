# A method the program adds to `module Comparable` answers for a Rational
# that is held boxed (--int-overflow=promote holds every Rational so, as a
# big one may need), also when it calls another such method on self.
module Comparable
  def tag = "cmp"
  def mark(x) = "m#{x}"
  def both = [tag, mark(2)]
end
p Rational(3, 4).tag
p 3.tag
r = 1r / 3
p r.mark(1), r.both
p 0.5.to_r.both
