# A send of a computed name on self runs an instance's method; one on its class runs the class's.
class Shape
  def self.make(n) = "Shape.make #{n}"
  def make(n) = "make #{n}"
  def both(n, x) = [send(n, x), self.class.send(n, x)]
end
p Shape.new.both(:make, 1)
