# A call in a method body that may run before the class defines its
# method_missing: refused.
class Object; def blorp(*) = "obj"; end
module Q; private def blorp = 1; end
class K; end
def f = K.blorp
p f
class Object; extend Q; end
p((f rescue "NoMethodError"))
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p f
