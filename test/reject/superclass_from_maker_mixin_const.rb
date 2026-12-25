# A superclass that a method call returns. The method's module finds the
# block's constant through a mixin.
class Base
  X = :base
end
X = :top
module Z
  X = :mixed
end
module D
  def self.make = Class.new(Base) { def x = X }
end
D.include(Z)
class S < D.make; end
p S.new.x
