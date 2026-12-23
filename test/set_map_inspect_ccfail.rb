require "set"
class L
  def initialize(s) = @s = s
  def inspect = @s
end
str = +"x"
s = Set[L.new(str)]
a = s.map { |x| x.inspect }
a[0] << "!"
p str
