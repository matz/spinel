# A super from a method of a class below BasicObject that includes Kernel
# reaches Kernel's (delegate.rb's `__getobj__.methods(all) | super`): the
# method lists of self, a subclass's own and its included module's too

module BssExtra
  def extra; end
  def extra_private; end
  private :extra_private
  def extra_protected; end
  protected :extra_protected
end

class BssBase < BasicObject
  include ::Kernel
  def methods(all = true) = [:t] | super
  def public_methods(all = true) = [:t] | super
  def protected_methods(all = true) = [:t] | super
end

class BssD < BssBase
  include ::BssExtra
  def own; end
end

d = BssD.new
p d.methods.include?(:extra), d.methods.include?(:extra_protected), d.methods.include?(:own), d.methods.include?(:t)
p d.methods.include?(:extra_private)
p d.public_methods.include?(:extra), d.public_methods.include?(:extra_protected)
p d.protected_methods.include?(:extra_protected), d.protected_methods.include?(:extra)
p d.private_methods.include?(:extra_private)
