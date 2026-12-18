# A parameter default that calls a method the program reopens on Array
# (`n = x.size`, where `size` pushes) runs the program's method, not the
# builtin: on the copy a general Array becomes, its push would be lost.
class Array
  def size
    push("z")
    0
  end
end
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
# @rbs (Array[String], ?Integer) -> Array[String]
def safe(x, n = x.size)
  x += ["y"]
  x << "q"
end
def fill(y) = y << :s
sb = StrBox.new
safe(sb.items)
fill(sb.items)
p sb.items
