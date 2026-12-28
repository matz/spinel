# Kernel's lists and queries name a def inside a statement of its reopened body where that statement has run
module Kernel
  begin
    raise "x"
    def never = 1
  rescue
    def seen = 2
    private def hid = 3
  end
end
p Kernel.instance_methods(false).include?(:never), Kernel.instance_methods(false).include?(:seen)
p Kernel.instance_methods.include?(:never), Kernel.instance_methods.include?(:seen)
p Kernel.private_instance_methods(false).include?(:hid), Kernel.instance_methods(false).include?(:hid)
p Kernel.public_instance_methods(false).include?(:seen), Kernel.private_instance_methods(false).include?(:never)
p Object.instance_methods(false).include?(:seen), Object.instance_methods.include?(:seen)
p Kernel.method_defined?(:never), Kernel.method_defined?(:seen), Object.method_defined?(:never)
p Kernel.private_method_defined?(:hid)
class T; end
p T.instance_methods.include?(:seen), T.new.respond_to?(:seen), T.new.respond_to?(:never)
