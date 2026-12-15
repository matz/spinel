# spinel: reject-unsupported: the argument would be copied
class A
  def reset(arr) = self
end

class B
  #: (Array[untyped]) -> B
  def reset(arr)
    first(arr)
    self
  end

  def first(a) = second(a)
  def second(a) = third(a)
  def third(a) = fourth(a)
  def fourth(a) = a << 2
end

#: (Array[Integer]) -> void
def run(x)
  [A.new, B.new].each { |o| o.reset(x) }
  p x
end
run([1])
