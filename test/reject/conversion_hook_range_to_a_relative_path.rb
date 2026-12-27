# spinel: reject-subclass: an implicit conversion through to_a of a value whose class only the run time knows, where the program redefines Range#to_a, is not supported
# `R = N::X` in module M reads M::N::X, an alias of Range, so `class M::R`
# reopens Range: the conversion below is refused.
module M
  module N; X = ::Range; end
  R = N::X
end
class M::R
  def to_a = [:redefined]
end
def f(v) = [*v]
p f([1, 1..3].last)
