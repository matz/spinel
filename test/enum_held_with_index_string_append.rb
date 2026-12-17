# with_index on an Enumerator held in a variable or answered by a method:
# its values are read boxed, a String appended to in place included.
e = [+"a"].each
e.with_index { |q, i| q << "0"; p q }
@e = [+"b"].each
@e.with_index { |q, i| q << "1"; p q }
def mk = [+"c"].each
mk.with_index { |q, i| q << "2"; p [q, i] }
mk.each_with_index { |q, i| q << "3"; p [q, i] }
mk.with_index(1).each { |q, i| q << "4"; p [q, i] }
f = [1, 2].each
f.with_index { |x, i| p x + i }
p(f.with_index.map { |x, i| x * i })
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new([+"a"].each).v.with_index { |q, i| q << "0"; p q }
Box.new([3, 4].each).v.with_index(10) { |q, i| p q + i }
