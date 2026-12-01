require "matrix"

# to_s / inspect, coerce, conversions
m = Matrix[[1, 2], [3, 4]]
puts m.to_s
puts m.inspect
puts Matrix.empty(0, 3).inspect
puts Vector[1, 2].to_s
p 2 * m
p 2 * Vector[1, 2]
p m.coerce(2).map(&:class)
p m.real?
p Matrix[[Complex(1, 2), 3]].conj
p Matrix[[Complex(1, 2), 3]].imaginary
p Matrix[[Complex(1, 2), 3]].real
p m.rect
p Matrix[[1, 2], [3, 4]].map(&:to_f)
p m.to_matrix.equal?(m)
p Matrix[[Rational(1, 2), 1]] * 2

# a Matrix subclass keeps its class through the class-side constructors
class MyMatrix < Matrix; end
p MyMatrix[[1, 2]].class
p MyMatrix.diagonal(1, 2).class
p MyMatrix.identity(2).class
# the blockless class-side enumerators build the receiver's class too
p MyMatrix.build(1, 2).each { |i, j| i + j }.class
p MyMatrix.combine(Matrix[[1]], Matrix[[2]]).each { |a, b| a + b }.class
