module M; def hi = "M"; end
module P; def hi = "P>" + super; end
class A; def hi = "A"; end
class B < A; end
B.include(M)
puts B.new.hi
A.prepend(P)
puts B.new.hi
