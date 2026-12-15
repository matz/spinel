# spinel: reject-unsupported: the argument would be copied
class A
  def read(arr) = arr.size
end

class B
  #: (Array[untyped]) -> Integer
  def read(arr) = (bump; arr.size)
  def bump = $x << 3
end

#: (Array[Integer]) -> void
def run(x)
  $x = x
  [A.new, B.new].each { |o| p o.read(x) }
end
run([1])
