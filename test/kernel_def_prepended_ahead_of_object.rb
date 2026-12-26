# A class that prepends Kernel calls Kernel's method, not Object's own one.
class Object; def greet; :obj; end; end
module Kernel; def greet; :ker; end; end
class Front; prepend Kernel; end
p Front.new.greet
