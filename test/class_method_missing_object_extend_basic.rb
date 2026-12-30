# A class below BasicObject has no Object on its class object's lookup path,
# so an extend of Object does not hide Object's method from it.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; extend Q; end
class D < BasicObject; def self.method_missing(n, *a) = "mm:#{n}"; end
class B < BasicObject; def self.method_missing(n, *a) = "mm:#{n}"; end
class C < B; end
module R; private def x = "r"; end
class B; extend ::R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p D.x
p K.x
p C.x
p B.x
