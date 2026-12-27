# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A class header that may reopen Range through a constant alias (alias_superclass_path): `M::R = Own` in N may write P::M::R through N's superclass, so it does not hide `M::R = Range`, and the splat is refused.
class Own; end
module M; R = Range; end
class P; module M; end; end
class N < P
  M::R = Own
end
class M::R; def to_a = [:x]; end
p [*(1..3)]
