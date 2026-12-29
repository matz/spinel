# A public method of a module that `class Object; extend Q; end` puts on every
# class object's lookup path answers K.x ahead of Object's own x and of K's
# method_missing. Spinel does not lower that call, so it refuses it.
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
class Object; def x = "o"; end
module Q; def x = "q"; end
class Object; extend Q; end
puts K.x
