# A call in a method body, made after the extend of Object but before the
# extended module gets its private method: Object's public method answers.
class Object; def blorp = "obj"; end
module Q; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
p f
module Q; private def blorp = 1; end
