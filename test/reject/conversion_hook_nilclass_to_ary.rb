# spinel: reject-subclass: an implicit conversion of a value of class NilClass through NilClass#to_ary, which the program redefines, is not supported
# NilClass#to_ary redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class NilClass
  def to_ary = [:h, 2]
end
v = nil
p([v].map { |a, b| b })
a, b = v
p b
