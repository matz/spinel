class Object; def blorp(*) = "obj"; def zorp(*) = "objz"; end
module Q; private def blorp(*) = 1; end
module R; private def zorp(*) = 2; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
class Object; extend Q if ARGV.size > 5; end
class Object; extend R if ARGV.empty?; end
def never = K.zorp(1 + 1)
p K.blorp(1 + 1)
