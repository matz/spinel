# A superclass that a method call returns. The method picks a class as it runs. (CRuby: 2.)
class Base
  def d = 1
end
class Other
  def d = 2
end
module D
  def self.make(k) = k ? Class.new(Base) : Class.new(Other)
end
class S < D.make(nil); end
p S.new.d
