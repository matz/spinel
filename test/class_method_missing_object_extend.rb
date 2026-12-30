# A module that `class Object; extend Q; end` puts on every class object's
# lookup path comes before Object's own method there. A private one sends an
# explicit-receiver call to the class's method_missing.
class Object
  def blorp = "obj"
  def zap = "obj zap"
end

module Q
  private def blorp = 1
end
module R
  include Q
end

class Object; extend R; end

class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
class L < K; end
module M
  def self.method_missing(n, *a) = "mm:#{n}"
end

p K.blorp
p L.blorp
p K.zap
# a module's class object does not descend from Object's singleton class
p M.blorp

# an extend of a superclass places the module on the subclass's path too
module P2; private def zop = 2; end
class Object; def zop = "obj zop"; end
class Base; extend P2; end
class Sub < Base
  def self.method_missing(n, *a) = "mm:#{n}"
end
class Other
  def self.method_missing(n, *a) = "mm:#{n}"
end
p Sub.zop
p Other.zop

# an undef in the extended module stops the lookup there too
module U2
  def zup = 3
  undef_method :zup
end
class Object; def zup = "obj zup"; end
class Object; extend U2; end
p Other.zup
