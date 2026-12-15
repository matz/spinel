# A computed send of `b` on a boxed receiver that may be a String or an
# instance of a class with a `b` reader.
class Net
  attr_reader :b
  def initialize(v) = @b = v
end

def check(o1, op)
  v = o1.__send__(op)
  p v
  p v.encoding if v.is_a?(String)
end

def direct(o) = o.b

[["xy", "b"], [Net.new(4), "b"], ["xy", "empty?"], [5, "zero?"]].each do |o, n|
  check(o, n.to_sym)
end
p direct("ab")
p direct("ab").encoding
p direct(Net.new(7))
