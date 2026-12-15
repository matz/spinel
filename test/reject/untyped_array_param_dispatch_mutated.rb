# spinel: reject-unsupported: which the method mutates
# A signed `Array[untyped]` parameter reached through a dispatch over two
# classes takes the caller's Array[Integer] as a general Array copy; the
# method appends to it, and the caller's array would never change. Refused,
# as the direct call is.
class A
  def reset(arr) = self
end

class B
  #: (Array[untyped]) -> B
  def reset(arr)
    arr << 2
    self
  end
end

#: (Array[Integer]) -> void
def run(x)
  [A.new, B.new].each { |o| o.reset(x) }
  p x
end
run([1])
