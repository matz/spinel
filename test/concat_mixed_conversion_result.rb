class Parts
  def to_ary = ["x", "y"]
end
x = Parts.new
p [0].concat(x, [3])
class Parts
  def to_ary = [1, 2] if ARGV.empty?
end
p [0].concat(x, [3])

# Retain the caller's typed array through a local alias.
class Choices
  def to_ary = (ARGV.empty? ? [1] : ["x"])
end
def append(a)
  a.concat(Choices.new, [2])
end
#: (Array[Integer]) -> Integer
def relay(xs)
  ys = xs
  append(ys)
  xs.size
end
p relay([0])
