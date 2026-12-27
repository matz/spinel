# NilClass reopened under another name answers `*` for a nil all the same: `k * 3`
# returns, and k is still nil after it.
N = NilClass
class N
  def *(other) = 5
end

def pick(i) = i > 5 ? i : nil

def scaled(i)
  k = pick(i)
  r = k * 3
  puts(k.nil? ? "nil" : "int")
  p r
  k
end

[9, 1].each { |i| p scaled(i) }
