# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_hash, which the program redefines, is not supported
# Range#to_hash redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Range
  def to_hash = {h: 1}
end
def g(**kw) = kw
v = (1..2)
p(g(**v)) rescue p $!.class
