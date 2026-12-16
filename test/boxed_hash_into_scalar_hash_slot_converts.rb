# A boxed Hash read into a slot of a Hash variant with scalar values (an
# ivar the program's stores make a Hash[String, String], here from a Proc's
# boxed answer) is converted: an empty `{}` built as a general Hash becomes
# an empty Hash of the slot's kind, rather than being read through a cast.
class Box2
  def initialize(pr)
    @h = pr.call
  end
  def h = @h
end
f = ARGV.size > 5 ? -> { 1 } : -> { {} }
b = Box2.new(f)
b.h["k"] = "v"
p b.h
g = -> { {"x" => "y"} }
p Box2.new(g).h
class Box3
  def initialize(pr)
    @h = pr.call
  end
  def h = @h
end
f3 = ARGV.size > 5 ? -> { 1 } : -> { {} }
b3 = Box3.new(f3)
b3.h[1] = 2
b3.h[3] = 4
p b3.h, b3.h.sum { |k, v| k + v }
