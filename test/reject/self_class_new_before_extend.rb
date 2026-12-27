# self.class.new that runs before and after an extend whose module has a `new`
# that gives an object of another class.
class Shape
  def e = 1
  def again = self.class.new.e
end
class Other
  def e = 2
end
module Makes
  def new = Other.new
end
shape = Shape.new
p shape.again
Shape.extend(Makes)
p shape.again
