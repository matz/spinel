# A parameter bound from an ivar widened after the fixpoint and from a typed
# local another call passes keeps the typed Array, and so does the hot local:
# neither is made the general Array nor boxed (infer-test checks both). The
# alias pushes its String only after the calls.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str"
  end
  def total(a) = a.size
  def run
    p total(@buf)
    x = Array.new(1000) { |i| i * 0.5 }
    s = 0.0
    200.times { x.each_index { |i| x[i] = x[i] * 1.0001; s += x[i] } }
    p total(x), s.round(3)
  end
end
f = F.new
f.run
f.foreign(true)
p f.instance_variable_get(:@buf)
