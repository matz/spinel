# spinel: reject-subclass: an implicit conversion of a value of class Float through Float#to_ary, which the program redefines, is not supported
# Float#to_ary redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Float
  def to_ary = [:h, 2]
end
v = 1.5
p([v].map { |a, b| b })
a, b = v
p b
