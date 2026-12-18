# spinel: reject-unsupported: Kernel#Complex of an object whose #to_c would be answered by method_missing
# ... CRuby calls method_missing(:to_c) and converts through its answer.
class M
  def method_missing(n, *a) = n == :to_c ? Complex(3, 4) : super
end
p Complex(M.new)
