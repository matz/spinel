# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A reopening through a constant alias of Range (Rng = Range) redefines
# Range#to_a, as a reopening of Range does: the implicit conversion below
# would not call it (CRuby does), so it is refused.
Rng = Range
class Rng
  def to_a = [:redefined]
end
def f(v) = [*v]
p f(1..3)
p f([4].first..5)
