# A Method of a class's own name, inspect or superclass, held across a later
# def of the name: its call, its ==, and a boxed class with no def.

class A; end
class B < A; def self.two(a, b = 1) = [a, b]; end
module M; end

BX = [A, 1, "s", nil]
boxed = BX[0].method(:name)
other = (B.method(:name) rescue nil)
p boxed.call
class B; def self.name = "later"; end
p boxed.call, B.name, other.class

shown = BX[0].method(:inspect)
module M; def self.inspect = "a module"; end
p shown.call, M.inspect

up = A.method(:superclass)
class Module; def superclass = "later"; end
p up == A.method(:superclass)
