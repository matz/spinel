# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# Range#to_a redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Range
  def to_a = [:h, 2]
end
v = (1..2)
p [*v]
def f(*a) = a.size
p f(*v)
