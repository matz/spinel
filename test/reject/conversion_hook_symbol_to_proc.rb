# spinel: reject-subclass: an implicit conversion of a value of class Symbol through Symbol#to_proc, which the program redefines, is not supported
# Symbol#to_proc redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Symbol
  def to_proc = proc { |x| :h }
end
v = :s
p([1, 2].map(&v)) rescue p $!.class
