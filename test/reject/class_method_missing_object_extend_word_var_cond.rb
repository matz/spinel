# A visibility word whose method name is a variable, under a condition, makes
# Q's x public. CRuby prints "q". Refused.
class Object; def x = "o"; end
module Q; private def x = "q"; n = :x; public(n) if true; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.x
