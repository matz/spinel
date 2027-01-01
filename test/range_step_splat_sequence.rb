# Range#step with a splatted or boxed step is an arithmetic sequence.
def st(r, *a) = r.step(*a)
p st(1..3, 2), st(1..3), (st(1..3, 2, 3) rescue $!)
p st(1..9, 3).to_a, st(1..9, 3).map { |x| x + 1 }, st(1..4, 2).class
st(1..9, 4).each { |x| p x }
def by(r, n) = r.step(n)
p by(1..3, 2), by(1..3, 0.5), by(1..9, 2).first(2), by(1..9, 2).size
none = []
p (1..3).step(*none), (1.0..2.0).step(*[0.5])
class Range
  alias_method :old_step, :step
  def step(*a) = [:new, old_step(*a)]
end
p (1..3).step(2), (1..3).step
