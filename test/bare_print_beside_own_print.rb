# A print with no argument prints $_ where it reaches the builtin's print,
# whatever classes of the program have a print of their own; a call that
# reaches one of those runs it.
$_ = "line\n"
print
$stdout.print
[1].each { print }

class Own
  def print = puts("own")
  def go = print
end
class Kid < Own
  def kid_go = print
end
Own.new.go
Kid.new.kid_go
Own.new.instance_eval { print }
print

# a method inherited by a class that has one
class Base
  def go = print
  def self.make = print
end
class Sub < Base
  def print = puts("sub")
  def self.print = puts("sub class")
end
Sub.new.go
Sub.make

# through a module
module Shows
  def show = print
end
class Shower
  include Shows
  def print = puts("shower")
end
Shower.new.show

# given by an alias, define_method, a reader
class Named
  def text = puts("text")
  alias print text
  def go = print
end
class Made
  define_method(:print) { puts "made" }
  def go = print
end
class Reads
  attr_reader :print
  def initialize = @print = 3
  def go = print
end
Named.new.go
Made.new.go
p Reads.new.go
print

# one object's own
o = Object.new
def o.print = puts("one")
o.print
print
