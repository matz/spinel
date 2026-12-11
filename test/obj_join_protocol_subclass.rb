# Two subclasses of one class whose objects answer a protocol the run time
# calls with no call of the program's (coerce, to_str, to_a for a splat,
# <=> for sort, deconstruct and deconstruct_keys for a pattern match):
# a slot that sees both keeps each object's own answer.

# coerce: an Integer's + and * ask the object
class Weight
  def initialize(w) = @w = w
  attr_reader :w
end
class Light < Weight
  def coerce(o) = [o, w]
end
class Heavy < Weight
  def coerce(o) = [o, w * 10]
end
def weight(i) = i.even? ? Light.new(i + 2) : Heavy.new(i + 3)
p 1 + weight(0), 2 * weight(1)

# to_str: a String's + and Array#join ask the object
class Tag
  def initialize(w) = @w = w
  attr_reader :w
end
class Short < Tag
  def to_str = "S#{w}"
end
class Long < Tag
  def to_str = "Long#{w}"
end
def tag(i) = i.even? ? Short.new(i + 2) : Long.new(i + 3)
p "x" + tag(0), "y" + tag(1), ["a", tag(0)].join

# to_a: a splat asks the object
class Cell
  def initialize(w) = @w = w
  attr_reader :w
end
class Pair < Cell
  def to_a = [w, 1]
end
class Single < Cell; end
def cell(i) = i.even? ? Pair.new(i + 2) : Single.new(i + 3)
def args(*a) = a
p args(*cell(0))
p args(*cell(1)).size

# <=>: sort and max ask the objects
class Rank
  def initialize(w) = @w = w
  attr_reader :w
end
class Low < Rank
  def <=>(o) = w <=> o.w
end
class High < Rank
  def <=>(o) = w <=> o.w
end
def rank(i) = i.even? ? Low.new(i + 2) : High.new(i + 3)
p rank(0) <=> rank(1), [rank(1), rank(0)].sort.map(&:w), [rank(0), rank(1)].max.w

# deconstruct and deconstruct_keys: a pattern match asks the object
class Shape
  def initialize(w) = @w = w
  attr_reader :w
end
class Sq < Shape
  def deconstruct = [:sq, w]
  def deconstruct_keys(keys) = { side: w }
end
class Circ < Shape
  def deconstruct = [:circ, w]
  def deconstruct_keys(keys) = { r: w }
end
def shape(i) = i.even? ? Sq.new(i + 2) : Circ.new(i + 3)
2.times do |i|
  case shape(i)
  in [:sq, n] then p [:sq, n]
  in [:circ, n] then p [:circ, n]
  end
  case shape(i)
  in { side: } then p side
  in { r: } then p r
  end
end

# deconstruct defined in the base, overridden in one subclass
class Form
  def initialize(w) = @w = w
  def deconstruct = [:form, @w]
end
class Round < Form
  def deconstruct = [:round, @w * 10]
end
class Flat < Form; end
def form(i) = i.even? ? Round.new(i + 2) : Flat.new(i + 3)
2.times do |i|
  case form(i)
  in [:round, n] then p [:round, n]
  in [:form, n] then p [:form, n]
  end
end
