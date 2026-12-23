class Net
  attr_reader :b unless ARGV.any?
end
def check(o, op) = o.__send__(op)
[["xy", "empty?"], [[1, 2], "size"]].each { |o, n| p check(o, n.to_sym) }

# Actually select the String builtin as well as compiling the unused arm.
[["abc", "b"], [[1], "length"]].each do |value, name|
  result = check(value, name.to_sym)
  p result
  p result.encoding if result.is_a?(String)
end
