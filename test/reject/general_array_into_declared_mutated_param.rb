# A general Array passed to a parameter an RBS signature declares as
# Array[String], which the method appends to: the argument is rebuilt as an
# Array[String] at the call, a copy, so the append would not reach the
# caller's array. It compiled and silently printed ["b", :s] (#825).
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end
# @rbs (Array[String]) -> void
def addz(a) = a << "z"
def fill(x) = x << :s
sb = StrBox.new
addz(sb.items)
fill(sb.items)
p sb.items
