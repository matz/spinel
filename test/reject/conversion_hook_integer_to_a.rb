# spinel: reject-subclass: an implicit conversion of a value of class Integer through Integer#to_a, which the program redefines, is not supported
# Integer#to_a redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Integer
  def to_a = [:h, 2]
end
v = 5
p [*v]
def f(*a) = a.size
p f(*v)
