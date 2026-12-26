# A class below BasicObject that includes Kernel finds Kernel ahead of
# Object, so it calls Kernel's method, not Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
class Bare < BasicObject; include ::Kernel; end
p Bare.new.greet
