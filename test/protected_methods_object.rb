# Object#protected_methods: an instance's protected methods through its chain
# (an included module's too), protected_methods(false) its class's own, and
# the list of a boxed value, whatever its class

module ProtExtra
  def extra; end
  def extra_protected; end
  protected :extra_protected
end

class ProtP
  include ProtExtra
  def own_prot; end
  protected :own_prot
  def pub; end
end

class ProtQ; end

p ProtP.new.protected_methods.sort
p ProtP.new.protected_methods(false)
[ProtP.new, ProtQ.new, 1, "x", nil].each { |o| p o.protected_methods.include?(:own_prot) }
p 1.protected_methods
p nil.protected_methods
