# spinel: reject-subclass: an implicit conversion of a value of class Integer through Integer#to_hash, which the program redefines, is not supported
# Integer#to_hash redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Integer
  def to_hash = {h: 1}
end
def g(**kw) = kw
v = 5
p(g(**v)) rescue p $!.class
