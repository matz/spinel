# spinel: reject-subclass: an implicit conversion of a value of class TrueClass through TrueClass#to_a, which the program redefines, is not supported
# TrueClass#to_a redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class TrueClass
  def to_a = [:h, 2]
end
v = true
p [*v]
def f(*a) = a.size
p f(*v)
