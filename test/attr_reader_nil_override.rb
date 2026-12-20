# A subclass overrides the superclass's attr_reader with a method that
# returns nil. A call through a receiver typed as the superclass runs the
# override, for a String attribute and for an object attribute.
class Thing
  def inspect = "#<Thing>"
end

class Hold
  attr_reader :name, :thing, :count

  def initialize
    @name = "w"
    @thing = Thing.new
    @count = 7
  end

  def own_name = name
  def own_thing = thing
  def label = "<#{name.inspect}>"
end

class Empty < Hold
  def name = nil
  def thing = nil
end

class Counted < Hold
  def name
    @reads = (@reads || 0) + 1
    nil
  end

  def reads = @reads
end

def name_of(h) = h.name
def thing_of(h) = h.thing
def count_of(h) = h.count

def nil_name?(h)
  n = h.name
  n.nil?
end

[Hold.new, Empty.new].each do |h|
  p name_of(h), thing_of(h), count_of(h), nil_name?(h)
  p h.own_name, h.own_thing, h.label
end

c = Counted.new
p name_of(c), name_of(c), c.reads
e = Empty.new
p e.name, e.thing
