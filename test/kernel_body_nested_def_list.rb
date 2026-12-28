# Kernel's own list is the only reader of the names
module Kernel
  begin
    raise "x"
    def never = 1
  rescue
    def seen = 2
  end
end
p Kernel.instance_methods(false).include?(:never), Kernel.instance_methods(false).include?(:seen)
