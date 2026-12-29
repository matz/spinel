class Object; def blorp(*) = "obj"; end
module Q; private def blorp(*) = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp(1 + 1)
class Object; extend Q if ARGV.empty?; end
p 1
