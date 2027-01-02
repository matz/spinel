public def each = yield(99)
p(lambda { [1].each { return 7 }; 9 }.call)
p(lambda { { a: 1 }.each { |k, v| return [k, v] }; 9 }.call)
n = 0
[1, 2].each { |x| n += x }
p n
KEPT = [1]
@held = [2]
$held = { b: 3 }
def made = [4]
p(lambda { KEPT.each { return 5 }; 9 }.call)
p(lambda { @held.each { |x| return x }; 9 }.call)
p(lambda { $held.each { |k, v| return v }; 9 }.call)
p(lambda { made.each { |x| return x }; 9 }.call)
class Thing
  attr_reader :n
  def initialize(n) = @n = n
end
THINGS = [Thing.new(6), Thing.new(7)]
p(lambda { THINGS.each { |x| return x.n }; 9 }.call)
SLICES = [3, 4].each_slice(1)
p(lambda { SLICES.each { |x| return x }; 9 }.call)
REALS = (1..2.5)
p(lambda { REALS.each { |x| return x }; 9 }.call)
