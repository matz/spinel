# A protected method of a module extended onto Object answers a caller
# whose self is kind of the module: refused.
class Object; def blorp = "obj"; end
module Q; protected def blorp = "q"; end
class Object; extend Q; end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
  def self.go = K.blorp
end
p K.go
