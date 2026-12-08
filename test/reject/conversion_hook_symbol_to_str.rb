# spinel: reject-subclass: an implicit conversion of a value of class Symbol through Symbol#to_str, which the program redefines, is not supported
# Symbol#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Symbol
  def to_str = "H"
end
v = :s
p("x" + v) rescue p $!.class
