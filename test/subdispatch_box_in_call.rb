# spinel: gc-stress
# A method only the subclasses define, called on a local held as their base
# inside a larger expression, boxes the local where the call starts. The
# local keeps the object while the arguments and the arms run and allocate;
# a local the call's own arguments rebind keeps the box rooted.

class Shape
  def initialize(w) = @w = w
end
class Circle < Shape
  def area(x)
    junk = (1..20).map { |i| "c#{i}" * 2 }
    x * @w + junk.size
  end
  def moved_area(x)
    junk = Array.new(20) { |i| [i, "m#{i}"] }
    x + @w + junk.size
  end
end
class Square < Shape
  def area(x)
    junk = Array.new(20) { |i| [i, "s#{i}"] }
    x - @w + junk.size
  end
  def moved_area(x)
    junk = (1..20).map { |i| "n#{i}" * 2 }
    x - @w - junk.size
  end
end
class Slot
  # @rbs @shape: Shape

  attr_reader :shape

  def initialize(shape) = @shape = shape
end
def make_shape(i) = i.even? ? Circle.new(i) : Square.new(i)
def fill_slot(i) = $slot = Slot.new(make_shape(i))

# two calls inside one sum: only the local holds the object
total = 0
6.times do |i|
  fill_slot(i)
  shape = $slot.shape
  $slot = nil
  total += (shape.area(i) & 0xffff) + shape.area(i + 1)
end
p total

# an argument that collects runs after the box is made
total = 0
6.times do |i|
  fill_slot(i)
  shape = $slot.shape
  $slot = nil
  total += (shape.area((GC.start; i)) & 0xffff) + 1
end
p total

# a while loop's local, inside an Array literal
total = 0
i = 0
while i < 6
  fill_slot(i)
  w = $slot.shape
  $slot = nil
  total += [w.area(i), w.area(i + 2)].sum
  i += 1
end
p total

# an each block parameter
shapes = (0...6).map { |k| Slot.new(make_shape(k)).shape }
total = 0
shapes.each { |s| total += (s.area(3) & 0xff) + s.moved_area(1) }
p total

# a local an argument rebinds, inside a sum
total = 0
6.times do |k|
  fill_slot(k)
  moved = $slot.shape
  $slot = nil
  total += (moved.moved_area((moved = nil; GC.start; k)) & 0xffff) + 1
end
p total

# nil's NoMethodError, from inside a sum
empty = Slot.new(nil).shape
begin
  total = (empty.area(1) & 3) + 1
rescue NoMethodError => e
  puts e.message
end
