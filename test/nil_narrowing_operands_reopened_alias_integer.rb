# Integer#+ under another name of Integer takes a nil: `3 + k` returns, and k is
# still nil after it.
I = Integer
class I
  alias old_plus +
  def +(other) = other.nil? ? 5 : old_plus(other)
end

def pick(i) = i > 5 ? i : nil

def added(i)
  k = pick(i)
  r = 3 + k
  puts(k.nil? ? "nil" : "int")
  p r
  k
end

[9, 1].each { |i| p added(i) }
