# An object held as its base class (`# @rbs @x: Base`) displays as its own
# class does: interpolation, puts, print and p ran the base's to_s and
# inspect, or printed the base's name for the default one.

# the base and a subclass both define to_s and inspect
class Shape
  def to_s = "shape"
  def inspect = "I-shape"
end
class Circle < Shape
  def to_s = "circle"
  def inspect = "I-circle"
end
class Square < Shape; end

class ShapeBox
  # @rbs @s: Shape

  attr_reader :s

  def initialize(s) = @s = s
end

[ShapeBox.new(Circle.new), ShapeBox.new(Square.new)].each do |h|
  s = h.s
  puts "#{s}"
  puts "<#{s}>"
  puts s
  p s
  print s, "\n"
end

# only the subclasses define them
class Animal
  def initialize(n) = @n = n
end
class Dog < Animal
  def to_s = "dog #{@n}"
end
class Cat < Animal
  def inspect = "cat #{@n}"
end

class AnimalBox
  # @rbs @a: Animal

  attr_reader :a

  def initialize(a) = @a = a
end

d = AnimalBox.new(Dog.new(1)).a
c = AnimalBox.new(Cat.new(2)).a
puts d
puts "#{d}"
p c
puts "[#{AnimalBox.new(nil).a}]"
p AnimalBox.new(nil).a

# none defines them: the default names the object's own class
class Vehicle; end
class Truck < Vehicle; end

class VehicleBox
  # @rbs @v: Vehicle

  attr_reader :v

  def initialize(v) = @v = v
end

v = VehicleBox.new(Truck.new).v
puts "#{v}".sub(/0x\h+/, "X")
puts "<#{v}>".sub(/0x\h+/, "X")

# a subclass that undefines to_s raises, and the base's own object keeps
# the base's to_s
class Tool
  def to_s = "tool"
end
class Saw < Tool
  undef_method :to_s
end
class Drill < Tool
  def to_s = "drill"
end

class ToolBox
  # @rbs @t: Tool

  attr_reader :t

  def initialize(t) = @t = t
end

[ToolBox.new(Tool.new), ToolBox.new(Drill.new), ToolBox.new(Saw.new)].each do |h|
  puts "<#{h.t}>"
  puts h.t
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end
