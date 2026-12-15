# spinel: reject-unsupported: the argument would be copied
class A
  def same(a, b) = a.equal?(b)
end

class B
  #: (Array[untyped], Array[untyped]) -> bool
  def same(a, b) = a.equal?(b)
end

#: (Array[Integer]) -> void
def run(x)
  [A.new, B.new].each { |o| p o.same(x, x) }
end
run([1])
