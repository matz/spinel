class Object; def blorp = "obj"; end
module Q; private def blorp = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
x = K.blorp
class Object
  if Time.now.year > 0
    extend Q
  else
    p :no
  end
end
p x, K.blorp
