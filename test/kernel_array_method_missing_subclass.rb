# Array() of a Hash, Range or Time subclass takes the builtin's to_a, not its method_missing.
class H < Hash
  def method_missing(n, *a) = super
  def respond_to_missing?(n, p = false) = false
end
class R < Range
  def method_missing(n, *a) = n == :to_a ? [:mm] : super
end
class T < Time
  def method_missing(n, *a) = n == :to_a ? [:mm] : super
end
class O
  def method_missing(n, *a) = n == :to_a ? [:mm] : super
end
h = H.new
h[1] = 2
p Array(h), Array(R.new(1, 3)), Array(T.at(0)).size, Array(O.new)
[h, R.new(1, 3), T.at(0), O.new].each { |x| a = Array(x); p a.size == 10 ? :time : a }
p [*h], [*R.new(1, 2)]
