# A call in a method body, where the extended module removes and defines
# the name again between the body and the call: refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.x
module Q; remove_method :x; end
p f
module Q; private def x = "q2"; end
p f
