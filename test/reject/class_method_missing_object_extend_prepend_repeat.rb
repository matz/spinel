# R prepends Q, which Object already includes. CRuby's extend of R skips Q as a
# repeat, so R's own public x answers ("r:o"). The record reads R's state
# through Q's private x: refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; include Q; end
module R; prepend Q; def x = "r:" + super; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
class Object; extend R; end
p K.x
def f = K.x
p f
