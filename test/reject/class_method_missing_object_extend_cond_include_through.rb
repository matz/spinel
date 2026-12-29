class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
module R; include Q if ARGV.empty?; end
class Object; include R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
class Object; extend Q if ARGV.empty?; end
p K.blorp
