# a class with its own superclass or ancestors leaves the builtin's answer to
# the other classes a boxed value holds
class P
  def self.superclass = 4
  def self.ancestors = "mine"
  def self.allocate = :pool
end
class Q < P; end
class R; end
BX = [P, R, Q, Integer, "s", Comparable]
p BX[0].superclass
p BX[1].superclass
p BX[2].superclass
p BX[3].superclass
begin; p BX[4].superclass; rescue NoMethodError => e; p e.message; end
begin; p BX[5].superclass; rescue NoMethodError => e; p e.message; end
x = BX[1].superclass
p x
p BX[0].ancestors
p BX[1].ancestors.first(2)
p BX[0].allocate
p BX[1].allocate.class
BX[1].superclass
begin; BX[5].superclass; rescue NoMethodError; p :module; end
