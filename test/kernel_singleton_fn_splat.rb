# Kernel's own singleton method of the name answers a splat call that names Kernel
module Kernel
  def self.raise(*a) = [:mine, a]
end
class B
  def raise(*a) = Kernel.raise(*a)
  def throw(a, b = 2) = ::Kernel.throw(*[a, b])
end
p B.new.raise(1, 2)
p(catch(:q) { B.new.throw(:q) })
