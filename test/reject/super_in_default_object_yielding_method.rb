# A super in the default of a parameter, into a method of Object's that
# yields, from an override a call with a block reaches.
class Object
  def twice(v = 1)
    yield v; yield 2
  end
end
class Shape
  def draw = twice { |x| p x }
end
class Loud < Shape
  def twice(v = (super(); 5))
    yield v
  end
end
Loud.new.draw
