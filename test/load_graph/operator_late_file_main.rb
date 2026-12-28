# Files a method loads may define a class's operators, replace them, or make
# its first object. A boxed == and <=> run the version that stands at the call,
# or Object's where none does yet, whichever file the def is in.
def order(a, b) = a <=> b
def same(a, b) = a == b
def load_defs = require_relative("operator_late_file_defs")
def load_maker = require_relative("operator_late_file_maker")

class Later
  def initialize(n) = @n = n
end
class Replaced
  def <=>(o) = 7
  def ==(o) = "first"
end
later = [Later.new(1), Later.new(1), 3]
replaced = [Replaced.new, Replaced.new, 3]
p order(later[0], later[1]), same(later[0], later[1]), order(later[2], 4)
p order(replaced[0], replaced[1]), same(replaced[0], replaced[1])
load_defs
p order(later[0], later[1]), same(later[0], later[1]), order(later[2], 4)
p order(replaced[0], replaced[1]), same(replaced[0], replaced[1])

# this file defines the operators after the late file has made an object
class Made
  attr_reader :n
  def initialize(n) = @n = n
end
load_maker
class Made
  def <=>(o) = n <=> o.n
  def ==(o) = n == o.n
end
p made_order($made, Made.new(6)), made_same($made, Made.new(5)), made_same($made, Made.new(6))
class Made
  def <=>(o) = 42
end
p made_order($made, Made.new(6)), made_order(1, 2)

# which initialize ran decides what an object has
class Set1
  def initialize = @a = 1
  def seen = [@a, @b]
end
first = Set1.new
class Set1
  def initialize = @b = 2.5
end
p first.seen, Set1.new.seen
