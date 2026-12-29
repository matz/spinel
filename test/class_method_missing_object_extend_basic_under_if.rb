# A conditional extend of Object is not on the lookup path of a class below
# BasicObject: it does not raise, and the call keeps Object's method.
class Object; def x = "o"; end
module Q; def x = "q"; end
class Object; extend Q if ARGV.empty?; end
class B < BasicObject; def self.method_missing(n, *a) = "mm:#{n}"; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p B.x
