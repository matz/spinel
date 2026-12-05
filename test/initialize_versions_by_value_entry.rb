# A class the compiler builds by value (its instances are plain structs) whose
# initialize is defined again after a `new` the program may run before or after
# it: `new` runs the initialize entry over the versions, which takes the object
# by address, as each version does.
class H
  def initialize = @x = 1
  def x = @x
end
h = Hash.new { |_, k| H.new.x }
p h[0]
class H; def initialize = @x = 2; end
p h[1]

class P
  def initialize(a, b) = (@s = a + b)
  def s = @s
end
mk = ->(a) { P.new(a, 10).s }
p mk.(1)
class P; def initialize(a, b) = (@s = a * b); end
p mk.(2)
p [mk.(3), P.new(4, 5).s]
