# spinel: reject-subclass: an implicit conversion through to_proc of a value whose class only the run time knows, where the program redefines Array#to_proc, is not supported
# A boxed Array at a `&` is converted at run time, through no to_proc of
# the program's (CRuby calls Array#to_proc): refused at the operand.
class Array
  def to_proc = proc { |v| v + first }
end
[:to_s, [5]].each do |x|
  p [1, 2].map(&x)
end
