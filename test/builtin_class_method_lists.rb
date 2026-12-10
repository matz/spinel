# instance_methods and its kin on a constant naming a builtin class or
# module list CRuby's names (sorted here: the order is not CRuby's).
# rubygems adds gem and gem_original_require to Kernel; they are dropped.
GEMS = [:gem, :gem_original_require]

def topd = 1

module Kernel
  def kre = 2
end

class String
  def shout = upcase
  private def hush = downcase
end

p String.instance_methods(false).sort - [:shout] == String.public_instance_methods(false).sort - [:shout]
p String.instance_methods(false).include?(:shout), String.instance_methods(false).size
p String.private_instance_methods(false).sort
p String.instance_methods.sort.size
p Integer.public_instance_methods(false).sort.first(12)
p Comparable.instance_methods.sort
p Comparable.instance_methods(false).sort
p Enumerable.instance_methods.sort.first(6)
p Array.private_instance_methods(false).sort
p Hash.instance_methods(false).size
p Struct.instance_methods(false).sort.first(4)
p BasicObject.instance_methods.sort
p BasicObject.private_instance_methods(false).sort
p Kernel.instance_methods(false).include?(:kre), Object.instance_methods(false).include?(:kre)
p Object.private_instance_methods(false).include?(:topd), Kernel.private_instance_methods(false).include?(:topd)
p (Kernel.private_instance_methods(false) - GEMS).sort.first(8)
p Float.protected_instance_methods, Float.instance_methods(nil) == Float.instance_methods(false)
p Integer.instance_methods.include?(:shout), Integer.instance_methods.include?(:kre)
