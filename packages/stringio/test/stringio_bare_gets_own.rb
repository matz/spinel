# A bare gets with a StringIO as self is StringIO's: in a subclass and in a module's method.
require "stringio"
class Lines < StringIO
  def next_line = gets
end
p Lines.new("a\n").next_line
module Next
  def next_line = gets
end
io = StringIO.new("b\n")
io.extend(Next)
p io.next_line
