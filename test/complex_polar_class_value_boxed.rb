# A class method read through a value typed a Class, whose instances answer
# a method of the same name: the class value's call is the class method.
class Box
  def initialize(v) = @v = v
  def v = @v
end

k = Box.new(Complex).v
p k.polar(2, 0)
p k.polar([2, "x"][0], [0, "x"][0])
p k.polar(3)
p k.rect(1, 2)
p k.rectangular(4)
begin
  k.polar(1, 2, 3)
rescue ArgumentError => e
  puts e.message
end
p Complex(3, 4).polar
