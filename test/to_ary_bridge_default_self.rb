# A #to_ary whose default reads the object (an instance variable, a call of
# its own method) runs that default on the object converted, where the
# conversion is the run time's (a boxed operand)
class Pair
  def initialize(v) = @v = v
  def tail = [@v + 1]
  def to_ary(x = @v, rest: tail) = [x, *rest]
end

class Sub < Pair
  def tail = [:sub]
end

class Other
  def to_ary = [:o, :p]
end

objs = [Pair.new(1), Sub.new(5), Other.new]
objs.each do |o|
  a, b = o
  p [a, b]
end
p objs.flatten
p objs.map { |o| [0] + o }
objs.each { |o| [o].each { |x, y| p [x, y] } }
