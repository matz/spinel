# spinel: reject-subclass: an implicit conversion through to_hash of a value whose class only the run time knows, where the program redefines Object#to_hash, is not supported
# Object#to_hash redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Object
  def to_hash = {h: 1}
end
def g(**kw) = kw
v = Object.new
p(g(**v)) rescue p $!.class
