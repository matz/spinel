# spinel: reject-subclass: an implicit conversion of a value of class Array through Array#to_str, which the program redefines, is not supported
# Array#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Array
  def to_str = "H"
end
v = [7]
p("x" + v) rescue p $!.class
