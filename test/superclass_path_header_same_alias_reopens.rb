# A path header reopens with the same superclass constant, set under a
# condition, when another class writes a constant of that name between.
class S; end
T = S if true
module M; end
class M::E < T; end
class Foo; T = 1; end
class M::E < T; def x = 1; end
p M::E.new.x, Foo::T
