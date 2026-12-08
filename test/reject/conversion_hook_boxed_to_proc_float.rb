# spinel: reject-subclass: an implicit conversion through to_proc of a value whose class only the run time knows, where the program redefines Float#to_proc, is not supported
# A boxed Float at a `&` is converted at run time, through no to_proc of
# the program's (CRuby calls Float#to_proc): refused at the operand.
class Float
  def to_proc = proc { |v| v * self }
end
[:to_s, 1.5].each do |x|
  p [1, 2].map(&x)
end
