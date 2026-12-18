# A rebinding whose value mutates the parameter through a parenthesized
# sequence ending in it (`(x.size; x).push`) is no rebinding. The scan once
# looped on such parentheses and the compiler hung.
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
$kept = []
def keep(a) = $kept << a
def safe(x)
  x += ((x.size; x).push("z"); ["y"])
  x << "q"
end
# @rbs (Array[String]) -> void
def addz(a) = safe(a)
def fill(y) = y << :s
sb = StrBox.new
addz(sb.items)
fill(sb.items)
p sb.items
