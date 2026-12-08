# `new` through a class value that may be a reopened builtin whose
# initialize the program defines empty: the builtin's empty value, as
# the call written on the class builds it.
class Array
  def initialize(*); end
end
class Hash
  def initialize(a, *); end
end
p Array.new(3) { |i| i * 2 }
p [Array, 2.5][0].new(3) { |i| i * 2 }
p [Hash, 2.5][0].new(5)
p [Hash, 2.5][0].new(5, 6)
p [Hash, 2.5][0].new(1, 2, 3)
args = [4, 5]
p [Array, nil][0].new(*args)
p [Hash, nil][0].new(*args)
p [String, 1][0].new("abc")
