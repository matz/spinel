# A call whose value its statement drops, in parentheses or not, hands the
# caller nothing: the copy a general Array becomes for a declared
# Array[String] parameter the method returns is not refused there.
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
# @rbs (Array[String]) -> Array[String]
def same(a) = a
def fill(y) = y << :s
sb = StrBox.new
(same(sb.items)); puts "done"
same(sb.items)
((same(sb.items)))
fill(sb.items)
p sb.items
