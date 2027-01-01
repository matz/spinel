# Calls that pass differing counts on to a builtin the enumerable library defines too.
class K
  def initialize(v) = @v = v
  def count(...) = @v.count(...)
end
k = K.new([3, 1, 2])
p k.count, k.count(1)
p k.count { |x| x > 1 }
