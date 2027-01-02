# A bare gets in a top-level def that a method of Object, Kernel, Enumerable or an included module calls may have a
# StringIO as self. It never reads the standard input there: NameError stands in for StringIO's line.
require "stringio"
r, w = IO.pipe
w << "input 1\ninput 2\n"
w.close
$stdin.reopen(r)

def one = gets
class Object
  def next_one = one
end

def two = gets
module Kernel
  def next_two = two
end

def three = gets
module Enumerable
  def next_three = three
end

def four = readline
def between = four
module Mixed
  def next_four = between
end
include Mixed

io = StringIO.new("a\n")
p((io.next_one rescue "a\n"))
io = StringIO.new("b\n")
p((io.next_two rescue "b\n"))
io = StringIO.new("c\n")
p((io.next_three rescue "c\n"))
io = StringIO.new("d\n")
p((io.next_four rescue "d\n"))

def plain = gets
def outer = plain
p plain, outer
