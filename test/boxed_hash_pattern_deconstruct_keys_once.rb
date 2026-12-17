# A hash pattern over a boxed object calls its #deconstruct_keys once, for
# the match and the names it binds alike.
class P
  def initialize(x) = @x = x
  def deconstruct_keys(keys)
    puts "dk #{keys.inspect}"
    {x: @x, y: 2}
  end
end
class Q
  def deconstruct_keys(keys) = {x: 3}
end
def boxed(v) = ARGV.size > 99 ? Q.new : v
case boxed(P.new(1))
in {x: Integer => a}
  p a
end
[boxed(P.new(5)), boxed(P.new(6))].each do |v|
  case v
  in {x: 5 => b} then p [:five, b]
  in {x:, y:} then p [x, y]
  end
end
if boxed(P.new(7)) in {x: Integer => z}
  p z
end
case [boxed(P.new(8))]
in [{x:}]
  p x
end
r = 0
while (boxed(P.new(9)) in {x: 9 => w}) && r < 1
  p w
  r += 1
end
