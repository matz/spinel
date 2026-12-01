require "matrix"

a = Matrix[[1, 2], [3, 4]]
b = Matrix[[5, 6], [7, 8]]
p a + b
p a - b
p a * b
p a * 2
p a * Vector[1, 1]
p a ** 2
p a ** 0
p -a
p a.hadamard_product(b)
p a.entrywise_product(b)
p a.combine(b) { |x, y| x * 10 + y }
p a * 0.5
p a.round(1)

# determinant, rank, trace
p a.determinant
p a.det
p Matrix[[2, 0, 1], [1, 3, 2], [1, 1, 1]].determinant
p a.rank
p Matrix[[1, 2], [2, 4]].rank
p a.trace
p a.tr

# inverse and division, exact with Rationals
p a.inverse
p a.inv
p a / b
p Matrix[[2.0, 0.0], [0.0, 4.0]].inverse
p (a * a.inverse) == Matrix.identity(2)

# errors
begin
  Matrix[[1, 2]] + Matrix[[1], [2]]
rescue ExceptionForMatrix::ErrDimensionMismatch => e
  puts "ErrDimensionMismatch"
end
begin
  Matrix[[1, 2], [2, 4]].inverse
rescue ExceptionForMatrix::ErrNotRegular
  puts "ErrNotRegular"
end
begin
  Matrix[[1, 2, 3]].determinant
rescue ExceptionForMatrix::ErrDimensionMismatch
  puts "ErrDimensionMismatch"
end
