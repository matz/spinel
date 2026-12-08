# spinel: reject-subclass: an implicit conversion of a value of class NilClass through NilClass#to_proc, which the program redefines, is not supported
# NilClass#to_proc redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class NilClass
  def to_proc = proc { |x| :h }
end
v = nil
p([1, 2].map(&v)) rescue p $!.class
