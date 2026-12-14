# A compact path under a constant a path write gives a Struct class (`Geo::Point
# = Struct.new`) comes before a `class Point` body that reopens it. In CRuby
# both Geo::Point::Formatter bodies are one class. The class of a path
# write is not made where the scope walk reaches the write, so the compiler
# has no class to place the first header under, and refuses the program.
# spinel: reject-compact-path: a constant that holds a Struct or Data class, is not supported here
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
