# A call in a method body, made before a later include into the extended
# module: refused.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
module R; end
class Object; extend R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.blorp
def f = K.blorp
p f
module R; include Q; end
p K.blorp
p f
