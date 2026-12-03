# method_defined? and its visibility forms on the Kernel module, by a name
# only the run time knows or on a Kernel value that may be nil, for the
# methods a `module Kernel` reopening defines and Kernel's own functions.
module Kernel
  def krv = 1
  private :krv
  protected def kp = :kp
  def kpub = 2
end

n = "krv"
n = nil if ARGV.size > 99
p Kernel.private_method_defined?(n)
p Kernel.private_method_defined?(n, false)
p Kernel.method_defined?(n)
p Kernel.public_method_defined?(n)

m = :kp
m = nil if ARGV.size > 99
p Kernel.protected_method_defined?(m)
p Kernel.method_defined?(m)
p Kernel.public_method_defined?(m)
p Object.protected_method_defined?(m)

k = Kernel
k = nil if ARGV.size > 99
p k.method_defined?(:kp)
p k.private_method_defined?(n)
p k.public_method_defined?(:kpub)
p k.method_defined?(m, false)

%w[kpub krv kp puts format zzz].each do |s|
  p [s, Kernel.public_method_defined?(s), Kernel.private_method_defined?(s),
     Kernel.protected_method_defined?(s), Object.private_method_defined?(s)]
end

[Kernel, Comparable].each do |v|
  p [v, v.private_method_defined?(:krv), v.private_method_defined?(:puts),
     v.method_defined?(:puts), v.private_method_defined?(:krv, false)]
end
