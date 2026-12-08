# spinel: reject-subclass: an implicit conversion through to_str of a value whose class only the run time knows, where the program redefines Object#to_str, is not supported
# Object#to_str redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Object
  def to_str = "H"
end
v = Object.new
p("x" + v) rescue p $!.class
