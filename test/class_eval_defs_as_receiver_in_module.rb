# A class_eval block of defs whose value a call takes as its receiver, in a
# module body: the defs are the class's, as in a statement or a write.
module Esc
  class Lit; end
  class Lit2; end
  class Lit3; end
end
module Esc
  x = Lit.class_eval { def cp = 1 }
  (Lit2.class_eval { def cp = 2 }).tap { }
  Lit3.class_eval { def cp = 3 }.itself
end
p Esc::Lit.new.cp
p Esc::Lit2.new.cp
p Esc::Lit3.new.cp
(Esc::Lit2.class_eval { def dq = 4 }).itself
p Esc::Lit2.new.dq

# Under a rescue modifier, and two calls deep.
module RM
  class K; end
  K.class_eval { def m = 1 }.itself.itself
  K.class_eval { def r = 2 }.itself rescue nil
end
p RM::K.new.m
p RM::K.new.r
p RM.instance_methods.sort
p RM::K.instance_methods(false).sort
