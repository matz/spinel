# A constant alias of Range written after the class body rebinds the
# constant only: the class body was the program's own class, so Range's
# to_a is not redefined and a splat converts by it.
class Rng
  def to_a = [:own]
end
p Rng.new.to_a
def f(v) = [*v]
p f([1, 1..3].last)
$VERBOSE = nil
Rng = Range
p f([1, 2..3].last)
