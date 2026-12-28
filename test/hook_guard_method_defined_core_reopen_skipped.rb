# A hook's `method_defined?` guard where the program can skip the word in a
# core reopening, or gives undef_method a meaning of its own.

module ImplA; def ra = "impl a"; end
module GA
  def self.included(base)
    base.include ImplA unless base.method_defined?(:clamp)
  end
end
catch(:t) { module Comparable; throw :t; undef_method :clamp; end }
class XA < String; include GA; end
p XA.new("a").respond_to?(:ra)

module ImplB; def rb = "impl b"; end
module GB
  def self.included(base)
    base.include ImplB unless base.method_defined?(:between?)
  end
end
module Comparable; def self.undef_method(*) = nil; undef_method :between?; end
class XB < String; include GB; end
p XB.new("b").respond_to?(:rb)
