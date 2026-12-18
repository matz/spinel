# A general Array passed to a parameter an RBS signature declares as
# Array[String] is copied into an Array[String] at the call. A method that
# answers the parameter hands the caller the copy where Ruby hands back the
# argument itself, so a push through either misses the other.
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
# @rbs (Array[String]) -> Array[String]
def same(a) = a
def fill(x) = x << :s
sb = StrBox.new
x = same(sb.items)
x << "q"
fill(sb.items)
p sb.items, x.equal?(sb.items)
