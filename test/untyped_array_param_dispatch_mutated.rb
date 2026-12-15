# A signed `Array[untyped]` parameter reached through a dispatch over two
# classes holds the caller's Array[Integer]; the method appends to it, and
# the caller's array sees the append, as in CRuby.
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

x = [1]
[A.new, B.new].each { |o| o.reset(x) }
p x
