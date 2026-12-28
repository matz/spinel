# An alias of Object#respond_to? the class then defines itself keeps the builtin.
class K
  def known = 1
  alias_method :respond_to_without_dyn?, :respond_to?
  def respond_to?(m, priv = false) = m.to_s.start_with?("dyn_") || respond_to_without_dyn?(m, priv)
  private def hid = 2
end
k = K.new
p k.respond_to?(:known), k.respond_to?(:dyn_x), k.respond_to?(:other), k.respond_to?(:hid), k.respond_to?(:hid, true)
p k.respond_to_without_dyn?(:dyn_x), k.respond_to_without_dyn?(:known)
