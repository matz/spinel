# A beginless Range's sequence known only at run time raises CRuby's
# TypeError once walked or sized: for a walk over Floats (a Float step or
# end) the begin's conversion to Float, for one over Integers its
# coercion; its last value is counted over Integers either way.
class Box
  def initialize(v) = @v = v
  def v = @v
end
def t
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
def b(x) = [x, 1][0]
t { p Box.new((..10).step(0.5)).v.to_a }
t { p b((..10).step(2)).to_a }
t { p b((..10.0).step(2)).to_a }
t { p b((..10).step(0.5)).map { _1 } }
t { p b((..10).step(0.5)).first(1) }
t { p b((..10).step(2)).size }
t { p b((..10).step(0.5)).size }
t { p (..10).step(0.5).size }
t { p b((..10).step(0.5)).last }
t { p b((..10).step(2)).first }
