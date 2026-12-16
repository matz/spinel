# A Hash a signature's parameter (Hash[String, String]) is handed out of a
# box is the caller's own object: a store the method makes is seen through
# the caller's name, the parameter is equal? to it, and one the method keeps
# and writes later is the caller's too. The box reached the seed only after
# the types settled (an ivar holding an empty `{}` nothing typed), and the
# parameter took a copy of it.
class Widget41k
end
class Gadget41k
  def initialize
    @h = {}
    @w = Widget41k.new(@h)
  end
  def h = @h
  def w = @w
end
class Widget41k
  # @rbs (Hash[String, String] values) -> void
  def initialize(values)
    values["k"] = "v"
    @kept = values
  end
  def later = @kept["z"] = "y"
  def same?(o) = @kept.equal?(o)
end
class Sprocket41k
  def initialize(count) = @count = count
end
k = ARGV.empty? ? Sprocket41k : Widget41k
p k.new(3).class
g = Gadget41k.new
p g.h
g.w.later
p g.h, g.w.same?(g.h)
h2 = {}
w2 = Widget41k.new(h2)
w2.later
p h2, w2.same?(h2)
