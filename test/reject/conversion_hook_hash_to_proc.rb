# spinel: reject-subclass: an implicit conversion of a value of class Hash through Hash#to_proc, which the program redefines, is not supported
# Hash#to_proc redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Hash
  def to_proc = proc { |x| :h }
end
v = {k: 1}
p([1, 2].map(&v)) rescue p $!.class
