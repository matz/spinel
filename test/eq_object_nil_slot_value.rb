# spinel: share
# The `==` of Object that a `super` below Struct or Data runs for a variable's
# nil may answer any value. For an object that `super` answers true or false,
# and either way its argument is evaluated once.

class Object
  def ==(o) = nil? ? o : equal?(o)
end
class Pair < Struct.new(:v)
  def ==(o) = super(note(o))
  def note(o)
    $n += 1
    o
  end
end
Point = Data.define(:v) do
  def ==(o) = super([o, 0].first)
end

$n = 0
$pair = Pair.new(1) if ARGV.size > 9
$point = Point.new(v: 1) if ARGV.size > 9
p $pair == 5, $pair == "five", $pair != 5, $pair === 5
p $point == 5, $point == [1], $point != nil, $point === 5
pair = Pair.new(1)
point = Point.new(v: [1])
$n = 0
p pair == Pair.new(1), pair == Pair.new(2), pair == 5, $n
p point == Point.new(v: [1]), point == Point.new(v: [2]), point == 5
boxed = [pair, point, 5]
p boxed.map { |x| x == pair }
