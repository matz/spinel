# A call in a body, where a module that the extended module includes removes
# and defines the name again between the body and the call: refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
module R; include Q; end
class Object; extend R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.x
module Q; remove_method :x; end
p f
module Q; private def x = "q2"; end
p f
