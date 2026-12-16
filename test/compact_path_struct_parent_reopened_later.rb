# A compact path under a Struct constant comes before a `class` body that
# reopens the Struct. Both Point::Formatter bodies are one class, as in
# CRuby. The compiler used to refuse the program.
Point = Struct.new(:x)

class Point::Formatter
  def left = "("
end

class Point
  def label = "point #{x}"
end

class Point::Formatter
  def right = ")"
end

f = Point::Formatter.new
puts f.left + Point.new(1).label + f.right
puts Point::Formatter.name
p defined?(Formatter)
