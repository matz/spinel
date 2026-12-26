# A class that prepends Kernel, or a module that includes Kernel at any
# depth, calls Kernel's method, not Object's own one. A prepend after an
# early visibility word counts too.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
class Front; prepend Kernel; end
module WithKernel; include Kernel; end
class FrontMod; prepend WithKernel; end
class LateFront
  begin; public :greet; rescue NameError; end
  prepend Kernel
end
module Deep0; include Kernel; end
module Deep1; include Deep0; end
module Deep2; include Deep1; end
module Deep3; include Deep2; end
module Deep4; include Deep3; end
module Deep5; include Deep4; end
module Deep6; include Deep5; end
module Deep7; include Deep6; end
module Deep8; include Deep7; end
module Deep9; include Deep8; end
module Deep10; include Deep9; end
module Deep11; include Deep10; end
module Deep12; include Deep11; end
module Deep13; include Deep12; end
module Deep14; include Deep13; end
module Deep15; include Deep14; end
module Deep16; include Deep15; end
module Deep17; include Deep16; end
module Deep18; include Deep17; end
module Deep19; include Deep18; end
module Deep20; include Deep19; end
class DeepFront; prepend Deep20; end
p Front.new.greet, FrontMod.new.greet, LateFront.new.greet, DeepFront.new.greet
