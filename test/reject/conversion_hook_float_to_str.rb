# spinel: reject-subclass: an implicit conversion of a value of class Float through Float#to_str, which the program redefines, is not supported
# Float#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Float
  def to_str = "H"
end
v = 1.5
p("x" + v) rescue p $!.class
