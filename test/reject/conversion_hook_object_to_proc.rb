# spinel: reject-subclass: an implicit conversion through to_proc of a value whose class only the run time knows, where the program redefines Object#to_proc, is not supported
# Object#to_proc redefined in a reopening is not what the implicit
# conversion below calls (CRuby calls it): refused at the conversion.
class Object
  def to_proc = proc { |x| :h }
end
v = Object.new
p([1, 2].map(&v)) rescue p $!.class
