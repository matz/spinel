# A superclass that a method call returns. The call reaches the later definition. (CRuby: 2.)
class Base
  def d = 1
end
class Other
  def d = 2
end
module D
  def self.make = Class.new(Base)
end
D.define_singleton_method(:make) { Class.new(Other) }
class S < D.make; end
p S.new.d
