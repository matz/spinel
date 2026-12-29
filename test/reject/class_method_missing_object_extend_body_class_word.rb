# A class-side public word after the extend lets Q's method answer: a call
# in a method body may run on either side of it, so it is refused.
class Object; def blorp(*) = "obj"; end
module Q; private def blorp = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
p f
class Object; extend Q; end
p f
K.public_class_method :blorp
p f
