# A hook's `method_defined?` guard on a builtin method whose core module or
# class the program reopens with a visibility word or an undef.

module ImplA; def ra = "impl a"; end
module GA
  def self.included(base)
    base.include ImplA unless base.method_defined?(:singleton_method)
  end
end
module Kernel; private :singleton_method; end
class XA; include GA; end
p XA.new.respond_to?(:ra)

module ImplB; def rb = "impl b"; end
module GB
  def self.included(base)
    base.include ImplB unless base.public_method_defined?("min_by", true)
  end
end
module Enumerable; protected :min_by; end
class XB < Array; include GB; end
p XB.new.respond_to?(:rb)

module ImplC; def rc = "impl c"; end
module GC
  def self.included(base)
    base.include ImplC unless base.method_defined?(:between?)
  end
end
module Comparable; private :between?; end
class XC < String; include GC; end
p XC.new("c").respond_to?(:rc)

module ImplD; def rd = "impl d"; end
module GD
  def self.included(base)
    base.include ImplD unless base.method_defined?(:clamp)
  end
end
module Comparable; undef_method :clamp; end
class XD < String; include GD; end
p XD.new("d").respond_to?(:rd)

# A word made public again, and a class of its own that defines the name.
module ImplE; def re = "impl e"; end
module GE
  def self.included(base)
    base.include ImplE unless base.method_defined?(:each_slice)
  end
end
module Enumerable; private :each_slice; public :each_slice; end
class XE < Array; include GE; end
p XE.new.respond_to?(:re)
class XF; def singleton_method(*) = 1; include GA; end
p XF.new.respond_to?(:ra)
