# spinel: reject-subclass: an implicit conversion of a value of class TrueClass through TrueClass#to_proc, which the program redefines, is not supported
# TrueClass#to_proc redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class TrueClass
  def to_proc = proc { |x| :h }
end
v = true
p([1, 2].map(&v)) rescue p $!.class
