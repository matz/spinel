# A program's own Module#extend_object makes the extend place nothing, so CRuby
# prints "o". The record does not tell: refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
class Module; def extend_object(o) = nil; end
class Object; extend Q; end
p K.x
