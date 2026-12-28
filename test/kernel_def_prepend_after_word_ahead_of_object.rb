# A prepend of Kernel after an early visibility word in the same class
# still makes the class call Kernel's method, not Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
class LateFront
  begin; public :greet; rescue NameError; end
  prepend Kernel
end
p LateFront.new.greet
