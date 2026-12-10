# spinel: gc-stress
# A method only the subclasses define, called on an object held as their
# base, dispatches on the object's class through a box. A local whose own
# slot is rooted, which nothing in the statement rebinds, keeps the object
# alive while the arms run and allocate; a receiver a call answers, or a
# local the arguments or a proc rebind, keeps the box rooted.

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
  def dropped_area(x)
    $slot = nil
    junk = (1..20).map { |i| "e#{i}" * 2 }
    x * @w + junk.size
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
  def dropped_area(x)
    $slot = nil
    junk = Array.new(20) { |i| [i, "d#{i}"] }
    x - @w + junk.size
  end
end
class Slot
  # @rbs @shape: Shape

  attr_reader :shape

  def initialize(shape) = @shape = shape
end
def make_shape(i) = i.even? ? Circle.new(i) : Square.new(i)
def fill_slot(i) = $slot = Slot.new(make_shape(i))

# a local nothing in the statement rebinds: only it holds the object
total = 0
6.times do |i|
  fill_slot(i)
  fast = $slot.shape
  $slot = nil
  GC.start
  total += fast.area(i)
end
p total

# a local an argument rebinds
total = 0
6.times do |i|
  fill_slot(i)
  moved = $slot.shape
  $slot = nil
  total += moved.moved_area((moved = nil; GC.start; i))
end
p total

# a captured local a proc rebinds while the arguments run
total = 0
6.times do |i|
  fill_slot(i)
  held = $slot.shape
  $slot = nil
  drop = -> { held = nil; GC.start; i }
  total += held.area(drop.call)
end
p total

# a receiver a call answers
total = 0
6.times { |i| total += Slot.new(make_shape(i)).shape.area(i) }
p total

# a receiver whose only reference the arm drops before it allocates
total = 0
6.times do |i|
  fill_slot(i)
  total += $slot.shape.dropped_area(i)
end
p total

# a parameter its method never reassigns
def area_of(shape, i) = shape.area(i) + shape.area(i + 1)
total = 0
6.times { |i| total += area_of(Slot.new(make_shape(i)).shape, i) }
p total

# a lambda parameter the body reassigns: its own slot holds the object
area_after_swap = ->(shape, i) do
  fill_slot(i)
  shape = $slot.shape
  $slot = nil
  shape.area(i)
end
total = 0
6.times { |i| total += area_after_swap.call(Slot.new(make_shape(1)).shape, i) }
p total

# each over an Array of them, and nil's NoMethodError
shapes = (0...6).map { |i| Slot.new(make_shape(i)).shape }
total = 0
shapes.each { |shape| total += shape.area(3) }
p total
empty = Slot.new(nil).shape
begin
  empty.area(1)
rescue NoMethodError => e
  puts e.message
end
