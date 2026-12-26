# A class that prepends a module that includes Kernel calls Kernel's
# method, not Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
module WithKernel; include Kernel; end
class FrontMod; prepend WithKernel; end
p FrontMod.new.greet
