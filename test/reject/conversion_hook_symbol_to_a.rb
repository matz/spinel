# spinel: reject-subclass: an implicit conversion of a value of class Symbol through Symbol#to_a, which the program redefines, is not supported
# Symbol#to_a redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Symbol
  def to_a = [:h, 2]
end
v = :s
p [*v]
def f(*a) = a.size
p f(*v)
