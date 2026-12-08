# spinel: reject-subclass: an implicit conversion through to_proc of a value whose class only the run time knows, where the program redefines Hash#to_proc, is not supported
# A boxed Hash at a `&` is converted at run time, through no to_proc of
# the program's (CRuby calls Hash#to_proc): refused at the operand.
class Hash
  def to_proc = proc { |v| [v, size] }
end
[:to_s, {a: 1}].each do |x|
  p [1, 2].map(&x)
end
