# A require in a method the program never calls by name, beside a
# method_missing that sends a name made at run time: the method_missing
# runs no earlier than an object of its class can, so the require cannot
# run ahead of the program's own `require "date"`
class A
  def initialize(x) = @x = x
  def method_missing(n, *a) = @x.__send__(n, *a)
end
def ld(p) = require(p)
require "date"
puts DateTime.now.year > 2000
p A.new([3, 1]).sort
