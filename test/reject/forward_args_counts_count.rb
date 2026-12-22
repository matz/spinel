# Differing counts into a builtin whose spread form is not known to work: refused.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class K
  def initialize(v) = @v = v
  def count(...) = @v.count(...)
end
k = K.new([3, 1, 2])
p k.count, k.count(1)
p k.count { |x| x > 1 }
