# A NilClass that answers `*`, by its own def, takes a nil: `k * 3` returns, and
# k is still nil after it.
class NilClass
  def *(other) = other + 100
end

def scaled(a, i)
  k = a[i]
  r = k * 3
  [r, k.nil?, k.inspect, k ? 1 : 2]
end

p scaled([4], 0)
p scaled([4], 1)
