# spinel: reject-subclass: an implicit conversion of a value of class TrueClass through TrueClass#to_hash, which the program redefines, is not supported
# TrueClass#to_hash redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class TrueClass
  def to_hash = {h: 1}
end
def g(**kw) = kw
v = true
p(g(**v)) rescue p $!.class
