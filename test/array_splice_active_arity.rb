class Child
  def to_ary = [1, 2]
end
x = Child.new
a = [:s, 0]
p (a[1, 1] = x).equal?(x)
p a
class Child
  def to_ary(x) = [x]
end
begin
  a[1..2] = x
rescue ArgumentError
  p :arity, a
end
