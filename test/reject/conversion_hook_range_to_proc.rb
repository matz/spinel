# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_proc, which the program redefines, is not supported
# Range#to_proc redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Range
  def to_proc = proc { |x| :h }
end
v = (1..2)
p([1, 2].map(&v)) rescue p $!.class
