# send of a writer with a splat on a receiver of several classes: an
# attr writer's arm takes the one element, beside a def's arm.
class Vehicle
  unless ARGV.size > 99 then attr_accessor :speed end
end
class Boat
  attr_accessor :speed
end
class Car
  def speed=(v)
    @speed = v * 2
  end
  def speed = @speed
end
def any(object, method, *args) = object.send(method, *args)
[Vehicle.new, Boat.new, Car.new].each do |o|
  p any(o, :speed=, 3)
  p any(o, :speed)
  begin
    any(o, :speed=, 1, 2)
  rescue ArgumentError => e
    p e.message
  end
  begin
    any(o, :speed=)
  rescue ArgumentError => e
    p e.message
  end
end
begin
  any([Boat.new, 1][1], :speed=, 4)
rescue NoMethodError => e
  p e.class
end
