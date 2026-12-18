# spinel: reject-unsupported: Kernel#Complex of an object whose #to_c takes arguments, a rest parameter
# ... CRuby calls it with none: ArgumentError for a required one, the conversion for a rest one.
class S
  def to_c(*a) = Complex(1, 2)
end
p Complex(S.new)
