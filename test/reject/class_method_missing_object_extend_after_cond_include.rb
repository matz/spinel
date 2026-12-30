class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
class Object; include Q if ARGV.empty?; end
class Object; extend Q; end
p f
