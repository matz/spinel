# spinel: reject-subclass: an implicit conversion through to_ary of a value whose class only the run time knows, where the program redefines Object#to_ary, is not supported
# Object#to_ary redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Object
  def to_ary = [:h, 2]
end
v = Object.new
p([v].map { |a, b| b })
a, b = v
p b
