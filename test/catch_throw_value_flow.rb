class Pt
  attr_reader :x
  def initialize(x) = @x = x
  def show = "pt#{@x}"
end
class Other
  def show = "other"
end

def find_pt(xs)
  catch(:found) do
    xs.each { |v| throw :found, v if v.is_a?(Pt) && v.x > 1 }
    Other.new
  end
end

p find_pt([Pt.new(1), Pt.new(2)]).show
p find_pt([Pt.new(0)]).show
r = catch(:none) { throw :none }
p r
r2 = catch { |tag| throw tag, Pt.new(7) }
p r2.x
nested = catch(:outer) do
  catch(:inner) { throw :outer, Pt.new(9) }
  Other.new
end
p nested.show
v = catch(:k) { 42 }
p v + 1
begin
  throw :missing, 1
rescue UncaughtThrowError => e
  p e.tag, e.value
end
k = catch(:kt) { Kernel.throw :kt, Pt.new(3) }
p k.show
class Runner2
  def throw(*) = nil
end
Runner2.new.throw
r3 = catch(:t) do
  Kernel.throw(:t, Pt.new(6))
  Other.new
end
p r3.show
r4 = catch(:t) do
  [0].each { ::Kernel.throw(:t, Pt.new(8)) }
  Other.new
end
p r4.show
