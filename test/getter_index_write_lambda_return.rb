# A `return` inside `lambda { }` leaves the lambda, not the getter, as one
# inside `->` does. Counting it as the getter's exit made the getter's
# answer "not an ivar", and `k.get[0] = "s"` wrote into an Integer Array
# that dropped the String.
class Nested
  def initialize = (@a = [1, 2])

  def get
    return @a = begin
      lambda { return 7 }.call
      @a
    end
  end
end

class Top
  def initialize = (@a = [1, 2])

  def get
    lambda { return 7 }.call
    @a
  end
end

class Arrow
  def initialize = (@a = [1, 2])

  def get
    -> { return 7 }.call
    @a
  end
end

n = Nested.new
n.get[0] = "s"
p n.get
t = Top.new
t.get[0] = "s"
p t.get
a = Arrow.new
a.get[0] = "s"
p a.get
