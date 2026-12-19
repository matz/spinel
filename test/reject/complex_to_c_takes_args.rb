# spinel: reject-unsupported: Kernel#Complex of an object whose #to_c takes arguments
# ... CRuby calls it with none: ArgumentError for a required one.
class S
  def to_c(x) = Complex(x, 2)
end
p Complex(S.new)
