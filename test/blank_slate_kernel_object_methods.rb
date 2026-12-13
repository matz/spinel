# The method lists of an instance of a class below BasicObject that includes
# Kernel (as delegate.rb's Delegator does): its chain, an included module's
# methods too

module BsExtra
  def extra; end
  def extra_private; end
  private :extra_private
  def extra_protected; end
  protected :extra_protected
end

class BsBase < BasicObject
  include ::Kernel
  def own; end
end

class BsD < BsBase
  include ::BsExtra
end

d = BsD.new
p d.methods.include?(:extra), d.methods.include?(:extra_protected), d.methods.include?(:own)
p d.public_methods.include?(:extra), d.public_methods.include?(:extra_protected)
p d.protected_methods.include?(:extra_protected)
p d.private_methods.include?(:extra_private)
p d.methods.include?(:puts), d.private_methods.include?(:puts)
