# private_method_defined? and its kin on a Kernel value read out of an
# Array or a Hash with a value of another kind, or through a parameter,
# answer for a method the program defines in Kernel as Kernel named
# directly does.
module Kernel
  def krv = 1
  private :krv
  def kpub = 2
end
k = [Kernel, Comparable][0]
p k.private_method_defined?(:krv)
p k.public_method_defined?(:krv)
p k.method_defined?(:krv)
p k.private_method_defined?(:kpub)
p k.public_method_defined?(:kpub)
p k.private_method_defined?(:puts)
h = { k: Kernel, c: Comparable }
p h[:k].private_method_defined?(:krv)
p h[:c].private_method_defined?(:krv)
p [Kernel, 1][0].private_method_defined?(:krv)
def pick(x) = x
p pick(Kernel).private_method_defined?(:krv)
p Kernel.private_method_defined?(:krv)
p Object.private_method_defined?(:krv)
