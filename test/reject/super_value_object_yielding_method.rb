# A super whose value is read, into a method of Object's that yields, from an
# override a call with a block reaches.
class Object
  def twice(&b)
    yield 1; yield 2
  end
end
class Shape
  def draw = twice { |x| p x }
end
class Loud < Shape
  def twice(&b)
    r = super
    [r, 1]
  end
end
Loud.new.draw
p Loud.new.twice { |x| p x }
