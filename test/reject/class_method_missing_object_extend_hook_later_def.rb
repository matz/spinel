# The hook is defined after the call. CRuby raises NoMethodError at the call
# (Q's private blorp stands first and K has no hook yet). Refused.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class K; end
class Object; extend Q; end
p((K.blorp rescue "NoMethodError"))
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.blorp
