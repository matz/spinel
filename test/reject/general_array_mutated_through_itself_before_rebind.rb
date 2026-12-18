# A first-statement rebinding that mutates the parameter first, through a
# call answering it (`x.itself.push`), is no rebinding: the push lands on the
# copy a general Array passed to a declared Array[String] parameter becomes.
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
$kept = []
def keep(a) = $kept << a
def safe(x)
  x += (x.itself.push("z"); ["y"])
  x << "q"
end
# @rbs (Array[String]) -> void
def addz(a) = safe(a)
def fill(y) = y << :s
sb = StrBox.new
addz(sb.items)
fill(sb.items)
p sb.items
