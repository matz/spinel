# spinel: reject-subclass: an implicit conversion through to_proc of a value whose class only the run time knows, where the program redefines String#to_proc, is not supported
# A boxed String at a `&` is converted at run time, through no to_proc of
# the program's (CRuby calls String#to_proc): refused at the operand.
class String
  def to_proc = proc { |v| "#{self}#{v}" }
end
[:to_s, "s"].each do |x|
  p [1, 2].map(&x)
end
