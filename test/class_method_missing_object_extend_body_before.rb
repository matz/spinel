# A call in a method body that runs before a later extend of Object: the
# call asks at run time whether the extend has run, and Object's public
# method answers.
class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
def f = K.blorp
p f
class Object; extend Q; end
