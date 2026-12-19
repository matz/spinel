# A method whose body only raises answers no value, nil included: an
# abstract base method (`raise NotImplementedError`) left the return of
# every override beside it nilable, so a call through the base class
# returned a nil-flagged sp_ofloat / sp_oint where each override answers a
# plain Float or Integer.
class Shape
  def area
    raise NotImplementedError, "#{self.class} must implement area"
  end

  def sides = raise(NotImplementedError, "sides")

  def label(loud)
    if loud
      raise ArgumentError, "no label"
    else
      raise NotImplementedError, "label"
    end
  end
end

class Square < Shape
  def initialize(s) = @s = s
  def area = @s * @s
  def sides = 4
  def label(loud) = loud ? "SQUARE" : "square"
end

class Circle < Shape
  def initialize(r) = @r = r
  def area = 3.0 * @r * @r
  def sides = 0
  def label(loud) = loud ? "CIRCLE" : "circle"
end

# A body that may still answer nil keeps its nil.
class Maybe
  def value(b) = b ? raise(ArgumentError, "b") : nil
end

# A class that defines its own raise does not diverge.
class Quiet
  def raise(*) = nil
  def area = raise(NotImplementedError)
end

def area_of(s) = s.area
def sides_of(s) = s.sides

shapes = [Square.new(2.0), Circle.new(1.5)]
total = 0.0
shapes.each { |s| total += area_of(s) }
p total
p shapes.sum { |s| sides_of(s) }
p shapes.map { |s| s.label(true) }
begin
  area_of(Shape.new)
rescue NotImplementedError => e
  p e.message
end
begin
  Shape.new.sides
rescue NotImplementedError => e
  p e.message
end
p Maybe.new.value(false)
p Quiet.new.area
