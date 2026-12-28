# Calls in a method body, a lambda and a block, on both sides of the one
# change that takes them to the hook: a later extend of Object, or a later
# private def in the extended module.
class Object; def blorp(*) = "obj"; end
module Q; private def blorp = 1; end
class K
  def self.method_missing(n, *a) = "mm:#{n}:#{a.size}"
end
def f = K.blorp
l = -> { K.blorp(2) }
p f
p l.call
class Object; extend Q; end
p f
p l.call
[1].each { p f }

module R; end
class J; def self.method_missing(n, *a) = "mmJ:#{n}:#{a.size}"; end
class Object; def zorp(*) = "objz"; end
class Object; extend R; end
def g = J.zorp(1, 2)
p g
module R; private def zorp = 1; end
p g
