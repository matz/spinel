# A `system` of Kernel's own singleton is what `Kernel.system` calls.
module Kernel
  def self.system(*a, **k) = [:own, a, k]
end
p Kernel.system("echo no", out: 1)
