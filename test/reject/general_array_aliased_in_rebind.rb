# A rebinding whose value makes another name for the parameter (`y = x`)
# leaves the argument reachable: a push through that name lands on the copy
# a general Array passed to a declared Array[String] parameter becomes.
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
$g = nil
# @rbs (Array[String]) -> Array[String]
def addz(x)
  x += (y = x; y << "z"; ["y"])
  
  x << "q"
end
def fill(y) = y << :s
sb = StrBox.new
addz(sb.items)
fill(sb.items)
p sb.items
