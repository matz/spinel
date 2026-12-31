class Object; def blorp = "obj"; end
module Q; def blorp = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
p f
class Object; extend Q if ARGV.empty?; end
p :after
