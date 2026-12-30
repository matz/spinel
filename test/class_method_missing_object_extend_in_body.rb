# A call in a method body or a lambda that the program makes after the
# extend of Object always runs after it: the hook answers.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class Object; extend Q; end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
  def self.go = K.blorp
end
def f = K.blorp
p f
p K.go
pr = -> { K.blorp }
p pr.call
