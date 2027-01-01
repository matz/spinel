# A method of the program's named as a builtin's (Range#step, Integer#pow, Array#include?, Array#pop), called on
# one of several classes that all define it: its answer types the call, which feeds its own argument unboxed.
class Unit
  def initialize(n) = @n = n
end
class Forest < Unit
  def step(x) = (x * 31 + @n) & 1048575
end
class Learner < Unit
  def step(x) = (x * 17 + @n) & 1048575
end
class Ones < Unit
  def pow(x) = (x * 7 + @n) & 1023
end
class Tens < Unit
  def pow(x) = (x * 5 + @n) & 1023
end
class Bag < Unit
  def include?(x) = x + [@n]
end
class Box < Unit
  def include?(x) = [@n] + x
end
class Pea < Unit
  def pop(s) = "#{s}p#{@n}"
end
class Queen < Unit
  def pop(s) = "#{s}q#{@n}"
end
class Stepper
  def initialize(step_u) = @stepper_u = step_u
  attr_reader :stepper_u
end
h0 = Stepper.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
v0 = 1
3.times { v0 = h0.stepper_u.step(v0) }
p v0
class Counter
  def initialize(pow_u) = @counter_u = pow_u
  attr_reader :counter_u
end
h1 = Counter.new(ARGV.empty? ? Ones.new(3) : Tens.new(4))
v1 = 1
3.times { v1 = h1.counter_u.pow(v1) }
p v1
class Lister
  def initialize(include_u) = @lister_u = include_u
  attr_reader :lister_u
end
h2 = Lister.new(ARGV.empty? ? Bag.new(3) : Box.new(4))
v2 = [1]
3.times { v2 = h2.lister_u.include?(v2) }
p v2
class Namer
  def initialize(pop_u) = @namer_u = pop_u
  attr_reader :namer_u
end
h3 = Namer.new(ARGV.empty? ? Pea.new(3) : Queen.new(4))
v3 = "s"
3.times { v3 = h3.namer_u.pop(v3) }
p v3
