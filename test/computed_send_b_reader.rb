# A computed send of String#b on a boxed receiver, where the program's only
# `b` is the reader of a class with no instances.
class Net
  attr_reader :b
end

def check(o1, op)
  v = o1.__send__(op)
  p v
  p v.encoding if v.is_a?(String)
end

[["xy", "b"], ["xy", "empty?"], [[1, 2], "size"], [5, "zero?"]].each do |o, n|
  check(o, n.to_sym)
end
