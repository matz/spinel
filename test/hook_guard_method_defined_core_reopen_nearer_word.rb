# A hook's `method_defined?` guard where a class or module nearer than the core
# module that owns the method has its own word or def for the name.

module ImplG; def rg = "impl g"; end
module GG
  def self.included(base)
    base.include ImplG unless base.method_defined?(:min_by)
  end
end
module Enumerable; private :min_by; end
class Array; public :min_by; end
class XG < Array; include GG; end
p XG.new.respond_to?(:rg)

# A nearer core module's own def of the name wins over Kernel's word.
module ImplH; def rh = "impl h"; end
module GH
  def self.included(base)
    base.include ImplH unless base.method_defined?(:singleton_method)
  end
end
module Kernel; private :singleton_method; end
module Comparable; def singleton_method(*) = 1; end
class XH < String; include GH; end
p XH.new("h").respond_to?(:rh)
