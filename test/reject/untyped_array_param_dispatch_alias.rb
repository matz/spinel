# spinel: reject-unsupported: the argument would be copied
class A
  def reset(arr) = self
end

class B
  #: (Array[untyped]) -> B
  def reset(arr)
    other = arr
    other << 2
    self
  end
end

#: (Array[Integer]) -> void
def run(x)
  [A.new, B.new].each { |o| o.reset(x) }
  p x
end
run([1])
