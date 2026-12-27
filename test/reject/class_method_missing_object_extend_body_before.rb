# A call in a method body that may run before a later extend of Object:
# refused.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
def f = K.blorp
p f
class Object; extend Q; end
