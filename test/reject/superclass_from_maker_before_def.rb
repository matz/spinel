# A superclass that a method call returns. The method is not there yet where the header runs: NoMethodError.
class Base
  def d = 1
end
class Other
  def d = 2
end
module D; end
class S < D.make; end
module D
  def self.make = Class.new(Base)
end
p S.new.d
