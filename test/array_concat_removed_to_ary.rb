class Pair
  def to_ary = [1, 2]
end
x = Pair.new
p [0].concat(x, [3])
class Pair
  remove_method :to_ary
end
a = [0]
begin
  a.concat([1], x)
rescue TypeError => e
  p e.message
end
p a
class Parent
  def to_ary = [4]
end
class Child < Parent
  def to_ary = [5]
end
child = Child.new
p [0].concat(child, [3])
class Child
  undef_method :to_ary
end
begin
  p [0].concat(child, [3])
rescue TypeError => e
  p e.message
end
begin
  p [0].freeze.concat(child, [3])
rescue FrozenError => e
  p e.class
end
class Required
  def to_ary(x) = [x]
end
r = Required.new
class Required
  remove_method :to_ary
end
begin
  p [0].concat(r, [3])
rescue TypeError => e
  p e.message
end
