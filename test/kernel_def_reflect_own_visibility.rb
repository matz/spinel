module Kernel
  def krv_own = 1
end
name = :krv_own
p Kernel.method_defined?(:krv_own, false)
p Kernel.method_defined?(name, false)
p Kernel.public_method_defined?("krv_own", false)
p Object.method_defined?(:krv_own, false)
module Kernel
  private :krv_own
end
p Kernel.private_method_defined?(:krv_own, false)
p Kernel.private_method_defined?(name, false)
p Kernel.public_method_defined?(name, false)
p Object.private_method_defined?(name, false)
