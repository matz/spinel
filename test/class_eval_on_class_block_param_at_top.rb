# A top-level Class.class_eval whose block takes a parameter adds its
# methods to Class as one without does: the parameter is Class itself.
Class.class_eval do |k|
  def hi = 1
  p k
end
class Foo; end
p Foo.hi
