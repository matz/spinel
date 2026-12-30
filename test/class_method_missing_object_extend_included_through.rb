# The extended module reaches the private method only through a module that
# Object already includes: CRuby adds no copy of it, and Object's public
# method answers.
class Object; def x = "o"; end
module Q; private def x = "q"; end
module R; include Q; end
class Object; include Q; end
class Object; extend R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.x
def f = K.x
p f
