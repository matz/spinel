# spinel: reject-subclass: an implicit conversion of a value of class Symbol through Symbol#to_ary, which the program redefines, is not supported
# Symbol#to_ary redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Symbol
  def to_ary = [:h, 2]
end
v = :s
p([v].map { |a, b| b })
a, b = v
p b
