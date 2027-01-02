# A program's own rand beside a boxed Random#rand: the call is a box where
# the argument can draw a Float
class Die
  def rand(n = 6) = 4
end

def roll(g, n) = g.rand(n)

p roll(Die.new, 6)
[1000, 2.5, 1.0..2.0, 1..6].each do |a|
  x = roll(Random.new(3), a)
  p x.class, x == Random.new(3).rand(a)
end

# and beside the class itself, whose draws come from the default generator
def roll_any(g, n) = g.rand(n)

p roll_any(Die.new, 6), roll_any(Random.new(3), 2.5).class
srand(1)
p roll_any(Random, 2.5).class
