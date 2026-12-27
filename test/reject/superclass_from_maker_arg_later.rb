# A superclass that a method call returns. The argument is no constant yet: NameError.
class Base
  def d = 1
end
class Other
  def d = 2
end
module D
  def self.make(k) = Class.new(Base) { define_method(:k) { k } }
end
class S < D.make(Later); end
class Later; end
p S.new.k
