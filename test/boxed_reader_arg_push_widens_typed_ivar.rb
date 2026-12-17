# A reader read on a receiver of several classes is boxed: each class's
# ivar may be an Array of another kind. A method that pushes into the
# parameter it is passed stores into that class's Array as it is, so an
# Array that cannot hold the pushed kind has to be the general one. It was
# left typed, and the push raised TypeError.

class IntBox
  attr_reader :items
  def initialize = @items = [1]
end
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end

# written from the constructor's argument, which keeps its identity
class ArgBox
  attr_reader :items
  def initialize(x) = @items = x
end

# Struct members
SA = Struct.new(:items)
SB = Struct.new(:items)

# a module's reader
module HasRows
  attr_reader :rows
end
class LA
  include HasRows
  def initialize = @rows = [1.5]
end
class LB
  include HasRows
  def initialize = @rows = ["s"]
end

def fill(x) = x << 5
def fill_f(x) = x << 2.5

boxes = [IntBox.new, StrBox.new]
kept = boxes[1].items
boxes.each { |o| fill(o.items) }
p boxes.map(&:items), kept.equal?(boxes[1].items)

shared = ["a"]
args = [IntBox.new, ArgBox.new(shared)]
args.each { |o| fill(o.items) }
p args.map(&:items), shared

structs = [SA.new([1]), SB.new(["b"])]
structs.each { |o| fill(o.items) }
p structs.map(&:items)

lists = [LA.new, LB.new]
lists.each { |o| fill_f(o.rows) }
p lists.map(&:rows)
