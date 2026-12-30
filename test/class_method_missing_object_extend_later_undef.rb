# An undef that a later reopening of an extended module writes takes the
# name away only for the calls after it.
class Object; def x = "o"; end
module Q; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.x
module Q; def x = 1; undef_method :x; end
p K.x
