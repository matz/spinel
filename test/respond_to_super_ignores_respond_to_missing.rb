class E
  def method_missing(n, *a) = n == :ghost ? 1 : super
  def respond_to_missing?(n, priv = false) = n == :ghost || super
  def respond_to?(n, include_all = false) = super(n, include_all)
end
p E.new.respond_to?(:ghost), E.new.respond_to?(:other)
class F
  def method_missing(n, *a) = n == :ghost ? 1 : super
  def respond_to_missing?(n, priv = false) = n == :ghost || super
  def respond_to?(n, include_all = false) = n == :zz || super
end
p F.new.respond_to?(:ghost), F.new.respond_to?(:zz), F.new.respond_to?(:other)
