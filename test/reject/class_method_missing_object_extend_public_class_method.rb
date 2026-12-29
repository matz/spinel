# K.public_class_method :x makes the extended private x public on K's class
# object, so CRuby calls it ("o" through super). Refused.
class Object; def x = "o"; end
module Q; private def x = super; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
K.public_class_method :x
p K.x
