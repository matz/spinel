# spinel: reject-subclass: an implicit conversion of a value of class String through String#to_hash, which the program redefines, is not supported
# String#to_hash redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class String
  def to_hash = {h: 1}
end
def g(**kw) = kw
v = "s"
p(g(**v)) rescue p $!.class
