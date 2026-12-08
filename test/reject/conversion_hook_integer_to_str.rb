# spinel: reject-subclass: an implicit conversion of a value of class Integer through Integer#to_str, which the program redefines, is not supported
# Integer#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Integer
  def to_str = "H"
end
v = 5
p("x" + v) rescue p $!.class
