# A send ignores visibility, so K.send(:x) calls the private x of the module
# that `class Object; extend Q; end` puts on K's lookup path. Spinel does not
# lower that call, so it refuses it.
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; extend Q; end
puts K.send(:x)
