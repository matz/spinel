# Kernel's reflection of a reopened Kernel's def reads its visibility where
# the query runs: a visibility word made after the query is not there yet
module Kernel
  def krv_m = 1
end
p Kernel.public_method_defined?(:krv_m)
p [Kernel.private_method_defined?(:krv_m), Kernel.method_defined?(:krv_m, false)]
module Kernel
  private :krv_m
end
p Kernel.public_method_defined?(:krv_m)
p [Kernel.private_method_defined?("krv_m"), Kernel.method_defined?(:krv_m)]
module Kernel
  public :krv_m
end
p Kernel.public_method_defined?(:krv_m)
module Kernel
  module_function :krv_m
end
p [Kernel.public_method_defined?(:krv_m), Kernel.private_method_defined?(:krv_m)]
module Kernel
  public def puts(*a) = $stdout.write(a.join("\n"), "\n")
end
p Kernel.public_method_defined?(:puts)
module Kernel
  private :puts
end
p Kernel.public_method_defined?(:puts)
module Kernel
  def krv_s = 1
  p Kernel.public_method_defined?(:krv_s)
  private :krv_s
  p [Kernel.public_method_defined?(:krv_s), private_method_defined?(:krv_s)]
end
module Kernel
  def krv_f = 1
  module_function :krv_f
  p Kernel.private_method_defined?(:krv_f)
end
module Kernel; private def krv_p = 1; end
module Kernel
  p Kernel.private_method_defined?(:krv_p)
  public :krv_p
  p Kernel.public_method_defined?(:krv_p)
end
module Kernel
  module_function
  public def krv_mp = 1
  private def krv_mq = 2
  protected def krv_mr = 3
  def krv_ms = 4
end
p [Kernel.public_method_defined?(:krv_mp), Kernel.private_method_defined?(:krv_mp)]
p [Kernel.public_method_defined?(:krv_mq), Kernel.private_method_defined?(:krv_mq)]
p [Kernel.protected_method_defined?(:krv_mr), Kernel.public_method_defined?(:krv_mr)]
p [Kernel.public_method_defined?(:krv_ms), Kernel.private_method_defined?(:krv_ms)]
module Kernel
  def krv_b = 1
end
[1].each { module Kernel; private :krv_b; end }
p Kernel.public_method_defined?(:krv_b)
puts "done"
