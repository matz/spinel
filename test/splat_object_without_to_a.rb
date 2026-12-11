# spinel: gc-stress
# A splat of an object that may lack #to_a (or whose #to_a answers nil)
# wraps the object in a new Array; the object stays alive while that Array
# is made.

class Cell
  def initialize(w) = @w = w
  attr_reader :w
end
class Pair < Cell
  def to_a = [w, 1]
end
class Single < Cell; end
class Blank < Cell
  def to_a = nil
end
def cell(i)
  case i % 3
  when 0 then Pair.new(i)
  when 1 then Single.new(i)
  else Blank.new(i)
  end
end
def args(*a) = a

# into an Array literal, then into a call's rest parameter
p [*cell(1)].size, [*cell(2)].size, [*cell(0)]
p args(*cell(4)).size, args(*cell(5)).size, args(*cell(3))

# in a loop that allocates between the splats
sum = 0
12.times do |i|
  a = [*cell(i)]
  junk = Array.new(4) { |k| "s#{k}" }
  sum += a.size * 10 + junk.size
end
p sum
