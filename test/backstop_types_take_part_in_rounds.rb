# Slots typed only by the backstops after the fixpoint (an ivar given only
# `[]`, a method whose value is a local given only `[]`, a global set from
# such an ivar) take part in one more run of the rounds, so the rules that
# follow an alias and widen a store see them

# an element read out of an Array filled through another name, whose
# reader's Array the block pushes onto: the push reaches the ivar
class Box
  def initialize(v) = @v = v
  def v = @v
end
class Ring
  attr_reader :members, :stuff
  def initialize
    @members = []
    @stuff = ["ok"]
  end
  def fill
    Box.new(members).v[0] = self
    members.each { |obj| h = obj.stuff; h << 42 }
  end
end
r = Ring.new
r.fill
p r.stuff

# a method whose value is the empty Array of a local
def id(v) = v
def none_yet
  out = []
end
p id(none_yet).group_by(&:itself)

# an empty Array an ivar holds, through a global a method sets, yielded
# back and pushed onto
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
class Keeper
  def initialize = @items = []
  def run
    keep(@items)
    y($g) { |v| v } << "s"
    p @items
  end
  def keep(a) = $g = a
end
Keeper.new.run
