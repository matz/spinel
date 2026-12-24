# A push through the reader of a boxed instance variable, directly or
# through a tap's block parameter copied to a local, lands in the Array
# the variable holds.
def y(v) = yield(v)
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
p(Box.new([1]).v.tap { |t| u = t; y(u << "s") { |v| v } })
x = Box.new([2])
x.v << "t"
p x.v
p(Box.new([3]).v.tap { |t| w = t; w.push(:z) })
