# A method the program adds to a body of Kernel or Object is a method of every
# value: one the program's Comparable, Enumerable or Integer calls with no
# receiver reads the value as its self, and an Integer's, a String's and a
# Symbol's all reach it.
module Kernel
  def tagged(x) = [x, self]
  def doubled(x) = yield(x) * 2
  private def hidden(x) = [:hidden, x, self.class]
  def puts(*a) = $stdout.write("own puts ", a.size, "\n")
end
class Object
  def open_def(x) = [x, self.class]
end
def top(x) = x + 1

module Comparable
  def c_tagged = tagged(1)
  def c_each = [1, 2].map { |i| tagged(i) }
  def c_doubled = doubled(3) { |v| v + 1 }
  def c_hidden = hidden(4)
  def c_open = open_def(5)
  def c_top = top(6)
  def c_puts = puts(7, 8)
end
class Integer
  def i_tagged = tagged(1)
  def i_puts = puts(9)
end
module Enumerable
  def e_tagged = tagged(1)
end

p "s".c_tagged, 5.c_tagged, 2.5.c_tagged, :a.c_tagged
p "s".c_each, 5.c_each
p "s".c_doubled, 5.c_doubled
p "s".c_hidden, 5.c_hidden
p "s".c_open, 5.c_open
p "s".c_top, 5.c_top
"s".c_puts
5.c_puts
p 5.i_tagged
5.i_puts
p [1].e_tagged, (1..2).e_tagged, { a: 1 }.e_tagged
[5, "s", :b, 1.5].each { |v| p v.c_tagged }
# ... and an IO in the same place answers with its own
[5, "s", $stdout, nil].each { |v| v.puts(1) }
