# A method of a reopened Module, Class or Kernel, called on a class, a
# module and a singleton class with an explicit receiver

class Module
  def m_m = :module
  private def m_priv = :priv
end
class Class; def c_m = :class; end
module Kernel; def k_m = :kernel; end
def top = :top
class A; end
module M; end

p A.m_m, M.m_m, A.c_m, A.singleton_class.m_m, A.singleton_class.c_m, A.k_m
p Class.new.m_m, Module.new.m_m
p(begin; M.c_m; rescue NoMethodError => e; e.message; end)

# visibility and reflection
p(begin; A.m_priv; rescue NoMethodError => e; e.message; end)
p A.send(:m_priv), A.public_send(:m_m), A.method(:m_m).call
p A.respond_to?(:m_m), A.respond_to?(:m_priv), M.respond_to?(:c_m)

# a singleton method of the class comes first
class B; def self.m_m = :own; end
class C < B; end
p B.m_m, C.m_m

# a top-level def stays private, and an instance does not get the method
p(begin; A.top; rescue NoMethodError => e; e.message; end)
p(begin; 1.m_m; rescue NoMethodError => e; e.message; end)
p(begin; A.new.m_m; rescue NoMethodError => e; e.message; end)

# Module#class_eval comes before a Kernel#class_eval of the program
module Kernel
  def class_eval(*args, &block) = raise("Kernel#class_eval")
end
class D; end
D.class_eval { def d_m = :d }
p D.new.d_m
p D.class_eval("1 + 1")
p A.k_m

# a singleton undef hides a method of a reopened Module
class Module; def probe = :module; end
class UnA
  def self.probe = :own
  class << self
    undef_method :probe
  end
end
class UnB
  def self.probe = :own
end
UnB.singleton_class.send(:undef_method, :probe)
class UnC; end
p(begin; UnA.probe; rescue NoMethodError => e; e.message; end)
p(begin; UnB.probe; rescue NoMethodError => e; e.message; end)
p UnC.probe

# an undef in an extended module hides it too, and so does respond_to?
module UnX
  def probe = :x
  undef_method :probe
end
module UnY
  include UnX
end
class UnD; extend UnX; end
class UnE; extend UnY; end
p(begin; UnD.probe; rescue NoMethodError => e; e.message; end)
p(begin; UnE.probe; rescue NoMethodError => e; e.message; end)
p [UnA.respond_to?(:probe), UnB.respond_to?(:probe), UnD.respond_to?(:probe), UnE.respond_to?(:probe), UnC.respond_to?(:probe)]
