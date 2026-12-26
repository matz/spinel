# A class that prepends Kernel through a constant that holds it calls
# Kernel's method, not Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
KernelAlias = Kernel
class FrontAlias; prepend KernelAlias; end
p FrontAlias.new.greet
