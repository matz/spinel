# A class that finds Kernel ahead of Object (below BasicObject with
# include Kernel, or with prepend Kernel) calls Kernel's method, not
# Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
class Bare < BasicObject; include ::Kernel; end
class Front; prepend Kernel; end
module WithKernel; include Kernel; end
class FrontMod; prepend WithKernel; end
p Bare.new.greet, Front.new.greet, FrontMod.new.greet
