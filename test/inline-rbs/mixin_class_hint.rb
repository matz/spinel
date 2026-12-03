# A --rbs signature for a class's copy of a mixed-in method that gives no
# pin of its own (an Array of objects is a hint) beside the module's
# signature: the copy has the class's, in either order of the two.
class Point
  def initialize(x) = @x = x
  def x = @x
end
module Echo
  def id(x) = x
end
class Left
  include Echo
end
class Right
  include Echo
end
v = [[Point.new(1)], "ab"]
p Left.new.id(v[0]).size, Right.new.id(v[1])
