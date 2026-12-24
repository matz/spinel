class A
  def set(n, v) = instance_variable_set(n, v)
end
class B < A
  def initialize; @x = 5; end
  def x = @x
end
b = B.new
b.set(["@", "x"].join, "five")
p b.x
p b.x.class
