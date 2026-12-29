# K.x answers with Object's public x on a run where the extend of Object does
# not run. On a run where it does, the private x of Q stands first on every
# class object's lookup path, and Spinel raises NotImplementedError at the
# extend.
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; extend Q if ARGV.size > 5; end
puts K.x
