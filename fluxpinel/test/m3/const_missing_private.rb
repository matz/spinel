# a private constant goes to const_missing, and its super says that it is private
def t = p((yield rescue [$!.class, $!.message]))
class A; X = 1; private_constant :X; def self.const_missing(n) = [:cm, n]; def self.x = X; end
class B; X = 1; private_constant :X; end
class C < A; end
module M; Y = 2; private_constant :Y; def self.const_missing(n) = super; end
class D; include M; def self.const_missing(n) = [:d, n]; end
t { A::X }
t { A.x }
t { B::X }
t { C::X }
t { M::Y }
t { D::Y }
t { A.const_get(:X) }
t { B.const_get(:X) }
t { A.const_get("X") }
t { Object.const_get("A::X") }
t { defined?(A::X) }
t { defined?(B::X) }
t { A::Nope }
t { A::X ||= 5 }
