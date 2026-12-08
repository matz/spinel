# spinel: reject-subclass: an implicit conversion of a value of class Hash through Hash#to_ary, which the program redefines, is not supported
# Hash#to_ary redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Hash
  def to_ary = [:h, 2]
end
v = {k: 1}
p([v].map { |a, b| b })
a, b = v
p b
