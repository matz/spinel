# The extended module prepends the module that holds the private method.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
module R; prepend Q; end
class Object; extend R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.blorp
def f = K.blorp
p f
