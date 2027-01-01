# dup of an object read out of a container drops its singleton methods, as dup
# of the object itself does, and clone keeps them.
class S
  attr_reader :v
  def initialize = @v = 3
  def hi = :hi
  def twice = [hi, hi]
end

class T < S
  def initialize_copy(other) = @v = other.v + 1
end

def tell(tag)
  r = begin
    yield
  rescue NoMethodError => e
    e.class
  end
  puts "#{tag}: #{r.inspect}"
end

[0].each do
  o = S.new
  boxed = [o, 1, "x"]
  def o.hi = [:own, super]
  def o.x = :x
  tell("held") { [boxed[0].hi, boxed[0].x, boxed[0].twice] }
  d = boxed[0].dup
  tell("dup") { [d.hi, d.twice, d.v, d.class] }
  tell("dup x") { d.x }
  tell("dup lists") { [d.singleton_methods, d.methods(false), d.respond_to?(:x)] }
  c = boxed[0].clone
  tell("clone") { [c.hi, c.x, c.twice, c.v, c.class] }
  tell("clone lists") { [c.singleton_methods.sort, c.methods(false).sort, c.respond_to?(:x)] }
  tell("dup of the clone") { [c.dup.hi, c.dup.singleton_methods] }
  tell("held after") { [boxed[0].hi, o.hi] }
end

t = T.new
class << t
  def hi = [:t, super]
end
h = { k: t, j: 2 }
d = h[:k].dup
tell("hook dup") { [d.hi, d.v, d.is_a?(T)] }
tell("hook clone") { [h[:k].clone.hi, h[:k].clone.v] }
tell("original") { [h[:k].hi, h[:k].v] }
