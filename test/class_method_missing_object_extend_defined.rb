# defined? asks the call, it does not make it: after the extend, Q's private
# blorp hides Object's, so defined? gives nil.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p defined?(K.blorp)
p K.respond_to?(:blorp)
