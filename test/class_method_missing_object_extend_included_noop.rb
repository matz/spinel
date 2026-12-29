# An extend of Object made after Object includes the module adds no copy, so
# Object's own public method answers, also from a method body and on a
# module receiver; a second extend changes nothing either.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; include Q; end
class Object; extend Q; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
module M; def self.method_missing(n, *a) = "mmM:#{n}"; end
def f = K.x
p K.x
p f
p M.x
