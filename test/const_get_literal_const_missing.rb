# A const_get of a literal name that the class does not hold goes to its const_missing, as `K::NAME` and a const_get of a
# name only the run gives do.
Top = :top
class Shape
  SIDES = 0
  SECRET = :secret
  private_constant :SECRET
  def self.const_missing(name)
    puts "missing #{name}"
    [self, name]
  end
  def self.look = const_get(:Area)
  def self.look_self = self.const_get("Area")
  def look = self.class.const_get(:Area)
  IN_BODY = const_get(:Early)
end
class Square < Shape
  Area = 16
end

p Shape.const_get(:Color), Shape.const_get("Color"), Square.const_get(:Color)
p Shape.const_get(:SIDES), Square.const_get(:SIDES), Shape.const_get(:SECRET)
p Shape.const_get(:Top), Shape.const_get(:String), Shape.const_get(:Top, false)
p Shape.look, Square.look, Shape.look_self, Square.look_self
p Shape.new.look, Square.new.look
p Shape::IN_BODY

module Lazy
  class << self
    def find = const_get(:Gone)

    private def const_missing(name) = "lazy #{name}"
  end
end
p Lazy.find, Lazy.const_get(:Lost)

module Hook
  def const_missing(name) = name == :Known ? 1 : super
end
class Hooked
  extend Hook
end
p Hooked.const_get(:Known)
begin
  Hooked.const_get(:Unknown)
rescue NameError => e
  puts e.message
  p e.name
end

# a name no constant can have is not the hook's
class Shape
  def self.look_bad = const_get(:"A-B")
end
begin
  Shape.look_bad
rescue NameError => e
  p e.class
end

# ...and one past ASCII is
class Shape
  def self.look_accent = const_get(:"Aé")
end
p Shape.look_accent, Shape.const_get("Aé")

# the receiver runs once
module Plans
  class Plan
    SIZE = 3
    def self.const_missing(name) = [:plan, name]
  end
end
def plans
  puts "plans"
  Plans
end
p Plans::Plan.const_get(:Gone), ::Plans::Plan.const_get(:SIZE)
p plans::Plan.const_get(:SIZE)

# no hook of its own
class Plain; end
begin
  Plain.const_get(:Color)
rescue NameError => e
  puts e.message
end

[:SIDES, :Other].each { |name| p Shape.const_get(name) }
