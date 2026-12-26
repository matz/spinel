# Array() of a Hash, Range or Time subclass that undefines to_a asks its method_missing.
class H < Hash
  undef_method :to_a
  def method_missing(n, *a) = n == :to_a ? [:mm, self.class] : super
end
class R < Range
  undef_method :to_a
  def method_missing(n, *a) = n == :to_a ? [:mm, self.class] : super
end
class T < Time
  undef_method :to_a
  def method_missing(n, *a) = n == :to_a ? [:mm, self.class] : super
end
p Array(H[1, 2]), Array(R.new(1, 3)), Array(T.at(0))
[H[1, 2], R.new(1, 3), T.at(0), 1].each { |v| p Array(v) }
