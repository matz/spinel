# A writer called on a boxed object between an attr writer and a later
# def of the name (and the other way round) runs the writer of its time.
def id(v) = v
id("s")
class W
  attr_accessor :x
end
w = id(W).new
w.x = 1
p w.x
p(w.x = 3)
p w.send(:x=, 4), w.x
class W
  def x=(v); @x = v * 10; end
end
w.x = 2
p w.x
p(w.x = 5)
p w.x
class V
  def y=(v); @y = v + 100; end
  def y = @y
end
v = id(V).new
v.y = 1
p v.y
p(v.y = 2)
p v.y
class V
  attr_writer :y
end
v.y = 3
p v.y
p(v.y = 4)
p v.y
