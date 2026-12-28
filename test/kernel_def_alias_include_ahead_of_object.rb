# A class below BasicObject that includes Kernel through a constant
# that holds it calls Kernel's method, not Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
KernelAlias = Kernel
class BareAlias < BasicObject; include ::KernelAlias; end
p BareAlias.new.greet
