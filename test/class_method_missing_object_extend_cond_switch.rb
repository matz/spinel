class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
p f
class Object; extend Q if Time.now.year > 0; end
p f
p K.blorp
