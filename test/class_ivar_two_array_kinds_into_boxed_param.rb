class K
  def initialize(f) = (@a = f ? [1] : [2.5])
  def go = m(@a)
  attr_reader :a
end
def m(arr); arr[0] = "s"; end
m(["x"])
k = K.new(true)
k.go
p k.a
