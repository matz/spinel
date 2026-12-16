# Kernel#Float, #Integer and #Complex of an Array, which a reopened Array
# gives the conversion methods
class Array
  def to_f = 2.5
  def to_int = 3
  def to_c = Complex(0, 1)
end
p Float([1])
p Integer([1])
p Complex([1])
xs = [[1], "x"][ARGV.size]
p Float(xs), Integer(xs), Complex(xs)
