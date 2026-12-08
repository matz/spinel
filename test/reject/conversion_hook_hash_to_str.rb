# spinel: reject-subclass: an implicit conversion of a value of class Hash through Hash#to_str, which the program redefines, is not supported
# Hash#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Hash
  def to_str = "H"
end
v = {k: 1}
p("x" + v) rescue p $!.class
