# spinel: reject-unsupported: `class Class` is not supported here: methods are added to Class only by a top-level `class Class` or `Class.class_eval { ... }`
# A `class Class` in a block names the builtin Class, as at the top level;
# left a class of the program's named Class, its mixins reached modules too
# (`Kernel.respond_to?(:top)` answered true).
module Mx; def top = "mx"; end
1.times do
  class Class; include Mx; end
end
p Integer.top
p Kernel.respond_to?(:top)
