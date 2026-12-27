# spinel: reject-subclass: an implicit conversion through to_a of a value whose class only the run time knows, where the program redefines Object#to_a, is not supported
# `O = Object; class O` reopens Object itself, so its to_a is Object#to_a,
# which a splat of any object calls in CRuby: refused, as for `class Object`.
O = Object
class O
  def to_a = [:redefined]
end
class Foo; end
def f(v) = [*v]
p f([1, Foo.new].last)
