# A call in a method body, before the module that the extended module
# prepends gets its private method: refused.
class Object; def blorp = "obj"; end
module Q; end
module R; prepend Q; end
class Object; extend R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
p f
module Q; private def blorp = 1; end
p f
