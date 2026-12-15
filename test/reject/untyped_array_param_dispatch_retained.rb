# spinel: reject-unsupported: the argument would be copied
class A
  def reset(arr) = @v = arr
  def size = @v.size
end

class B
  #: (Array[untyped]) -> Array[untyped]
  def reset(arr) = @v = arr
  def size = @v.size
end

#: (Array[Integer]) -> void
def run(x)
  objects = [A.new, B.new]
  objects.each { |o| o.reset(x) }
  x << 3
  objects.each { |o| p o.size }
end
run([1])
