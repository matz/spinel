# A general Array passed to a parameter an RBS signature declares as
# Array[String] is copied at the call, which is refused where the method
# mutates the parameter. A method that hands the parameter on to one that
# first binds it to a new Array (`x = x.dup`) mutates only that one, so the
# copy is never seen: compiled, not refused.
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
def safe(x)
  x = x.dup
  x << "z"
end
def safe_sum(x)
  x += ["y"]
  x << "z"
end
# @rbs (Array[String]) -> Array[String]
def addz(a) = safe(a)
# @rbs (Array[String]) -> Array[String]
def addy(a) = safe_sum(a)
def fill(y) = y << :s
sb = StrBox.new
p addz(sb.items), addy(sb.items)
fill(sb.items)
p sb.items
