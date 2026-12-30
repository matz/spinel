# The == of a package class nothing builds does not make a program's own
# comparison of a boxed value answer more than true or false.
require "set"

class Box
  def initialize(v) = @v = v
  def same?(o) = @v == o
end
p Box.new(ARGV.empty? ? 3 : "x").same?(3)
