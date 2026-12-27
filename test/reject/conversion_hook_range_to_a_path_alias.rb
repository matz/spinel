# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `M::Range = ::Range` and then `class M::Range` reopen Range itself, so
# its to_a is Range#to_a: the implicit conversion below is refused.
module M; end
M::Range = ::Range
class M::Range
  def to_a = [:redefined]
end
def f(v) = [*v]
p f(1..3)
