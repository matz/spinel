# A superclass that a method call returns. The class is there with another superclass: TypeError.
class Base
  def d = 1
end
class Other
  def d = 2
end
module D
  def self.make = Class.new(Base)
end
class S; end
class S < D.make; end
p S.new.d
