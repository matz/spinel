# spinel: reject-subclass: an implicit conversion through to_proc of a value whose class only the run time knows, where the program redefines Integer#to_proc, is not supported
# A boxed Integer beside a String at a `&` is converted at run time,
# through no to_proc of the program's (CRuby calls Integer#to_proc and
# String#to_proc): refused at the operand.
class Integer
  def to_proc = proc { |v| v * self }
end
class String
  def to_proc = proc { |v| "#{self}#{v}" }
end
[2, "s"].each do |x|
  p [1, 2].map(&x)
end
