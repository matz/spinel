# A file loaded inside a file that a method loads: what the main file did
# before the first of those loads has run by then, and what it does later
# may not have.
class Box
  attr_reader :v
  def initialize(v) = @v = v
  def ==(o) = o.is_a?(Box) && v == o.v
  def tag = "first"
end
class Crate
  def tag = "first"
end
def start = require_relative("load_inside_late_loaded_file/outer")
def pick(i) = [Box.new(1), "s", 3][i]
def crate(i) = [Crate.new, 3][i]
if ARGV.size < 5
  start
  p Inner.same(pick(0), pick(0)), Inner.same(pick(0), pick(1)), Inner.tag(pick(0))
end
class Box
  def ==(o) = "second #{o.class}"
  def tag = "second"
end
p Inner.same(pick(0), pick(0)), Inner.tag(pick(0))

# Two ways in, of which the first in the file does not run: the file is
# loaded after the second Crate#tag.
def one = require_relative("load_inside_late_loaded_file/one")
def two = require_relative("load_inside_late_loaded_file/two")
one if ARGV.size == 1
class Crate
  def tag = "second"
end
two
p Deep.tag(crate(0))
