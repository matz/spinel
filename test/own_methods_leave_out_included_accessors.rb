# The accessors a module declares are the module's: a class that includes it does not list them among its own methods.
module Gen
  attr_accessor :a, :b
  attr_reader :r
  def m = 1
end
class K
  include Gen
  attr_reader :own
  attr_accessor :b
  def d = 2
end
p K.instance_methods(false).sort
p K.public_instance_methods(false).sort
p K.private_instance_methods(false)
p K.method_defined?(:a, false), K.method_defined?(:b, false), K.method_defined?(:b=, false)
p K.public_method_defined?(:r, false), K.method_defined?(:a), K.method_defined?(:a=)
p (K.new.methods - Object.instance_methods).sort

# a subclass and a class value read at run time
class L < K
  attr_writer :a
end
p L.instance_methods(false), L.method_defined?(:a=, false), L.method_defined?(:a, false)
k = [K, 1][0]
p k.instance_methods(false).sort, k.method_defined?(:a, false)

# declared again in the class, it is the class's too
class Again
  include Gen
end
class Again
  attr_reader :a
end
p Again.instance_methods(false), Again.instance_method(:a).owner, Again.instance_method(:a=).owner

# through a module that includes the other
module Two
  include Gen
  attr_reader :t
end
class M
  include Two
end
p M.instance_methods(false), Two.instance_methods(false), M.method_defined?(:t, false), M.new.r

# asked before the class's own comes
module Plain
  def a = 1
  attr_reader :b
end
class Later
  include Plain
end
p Later.method_defined?(:a, false), Later.method_defined?(:b, false), Later.method_defined?(:a), Later.instance_methods(false)
class Later
  def a = 2
  attr_reader :b
end
p Later.method_defined?(:a, false), Later.method_defined?(:b, false), Later.instance_methods(false).sort
