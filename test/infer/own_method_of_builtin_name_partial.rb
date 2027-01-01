# A method of the program's named as a builtin's (Array#sample), called on one of two classes of which one lacks it:
# the builtin's answer still counts, and the call stays boxed.
class Unit
  def initialize(n) = @n = n
end
class Has < Unit
  def sample(x) = x + @n
end
class Lacks < Unit
end
class Holder
  def initialize(unit) = @unit = unit
  attr_reader :unit
end
h = Holder.new(ARGV.empty? ? Has.new(3) : Lacks.new(4))
v = 1
3.times { v = h.unit.sample(v) }
p v
