# The hook comes from a module that a later extend places on K's path. Before
# that extend, CRuby raises NoMethodError. Refused.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
module H; def method_missing(n, *a) = "mmH:#{n}"; end
class K; end
def f = K.blorp
p f
class Object; extend Q; end
p((f rescue "NoMethodError"))
class K; extend H; end
p f
