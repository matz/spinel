# spinel: reject-subclass: an implicit conversion of a value of class Float through Float#to_a, which the program redefines, is not supported
# Float#to_a redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Float
  def to_a = [:h, 2]
end
v = 1.5
p [*v]
def f(*a) = a.size
p f(*v)
