# A `T ||= Integer` between two `class M::C < T` headers does not change T,
# which a plain write gave a value before: the second header reopens.
class S; end
T = S
module M; end
class M::C < T; end
T ||= Integer
class M::C < T; def x = 1; end
p M::C.new.x
