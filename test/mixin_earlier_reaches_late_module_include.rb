module M1; def a = "m1"; end
module M2; end
class A; include M2; end
x = A.new
p((x.a rescue :nomethod))
module M2; include M1; end
module M3; include M2; end
class A; include M3; end
p x.a
