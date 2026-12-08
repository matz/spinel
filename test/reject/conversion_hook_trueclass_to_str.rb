# spinel: reject-subclass: an implicit conversion of a value of class TrueClass through TrueClass#to_str, which the program redefines, is not supported
# TrueClass#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class TrueClass
  def to_str = "H"
end
v = true
p("x" + v) rescue p $!.class
