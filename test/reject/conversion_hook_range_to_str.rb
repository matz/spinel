# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_str, which the program redefines, is not supported
# Range#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Range
  def to_str = "H"
end
v = (1..2)
p("x" + v) rescue p $!.class
