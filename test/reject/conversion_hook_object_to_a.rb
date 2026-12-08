# spinel: reject-subclass: an implicit conversion through to_a of a value whose class only the run time knows, where the program redefines Object#to_a, is not supported
# Object#to_a redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Object
  def to_a = [:h, 2]
end
v = Object.new
p [*v]
def f(*a) = a.size
p f(*v)
