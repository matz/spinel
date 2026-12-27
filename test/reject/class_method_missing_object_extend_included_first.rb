# An extend of a module that Object already includes changes nothing in
# CRuby, and the record does not say which came first: refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; include Q; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.x
