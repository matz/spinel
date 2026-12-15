# A compact path under a constant a path write gives a Struct class
# (`Geo::Point = Struct.new`) comes before a `class Point` body that
# reopens it. Both Geo::Point::Formatter bodies are one class, as in CRuby.
# The compiler used to refuse the program.
module Geo; end
Geo::Point = Struct.new(:x)
class Geo::Point::Formatter
  def left = "("
end
module Geo
  class Point
    def label = "point #{x}"
  end
end
class Geo::Point::Formatter
  def right = ")"
end
f = Geo::Point::Formatter.new
puts f.left + Geo::Point.new(1).label + f.right
puts Geo::Point::Formatter.name
