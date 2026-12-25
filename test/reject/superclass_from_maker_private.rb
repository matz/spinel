# A superclass that a method call returns. The method is private: NoMethodError.
class Base
  def d = 1
end
class Other
  def d = 2
end
module D
  def self.make = Class.new(Base)
  private_class_method :make
end
class S < D.make; end
p S.new.d
