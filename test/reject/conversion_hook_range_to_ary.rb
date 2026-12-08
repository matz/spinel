# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_ary, which the program redefines, is not supported
# Range#to_ary redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Range
  def to_ary = [:h, 2]
end
v = (1..2)
p([v].map { |a, b| b })
a, b = v
p b
