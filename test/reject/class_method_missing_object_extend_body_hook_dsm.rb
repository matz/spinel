# A hook that define_singleton_method makes runs inside the change's statement,
# before the private word: the switch's mark after the statement would be
# late for the call it makes. Refused.
class Object; def blorp = "obj"; end
module Q; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp
p f
Q.define_singleton_method(:method_added) { |n| p [:added, n, f] }
module Q; private def blorp = 1; end
p f
