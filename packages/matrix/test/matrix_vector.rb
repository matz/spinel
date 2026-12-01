require "matrix"

v = Vector[1, 2, 3]
w = Vector[4, 5, 6]
p v
p Vector.elements([1, 2])
p Vector.basis(size: 3, index: 1)
p Vector.zero(2)
p Vector.independent?(v, w)
p v[1]
p v.size
p v + w
p v - w
p v * 2
p v.inner_product(w)
p v.dot(w)
p v.cross_product(w)
p v.cross(w)
p Vector[3, 4].norm
p Vector[3, 4].r
p Vector[3.0, 4.0].normalize
p v.map { |x| x * x }
p v.collect2(w) { |x, y| x + y }
p v.each2(w).to_a
p v.to_a
p v.to_matrix
p v.covector
p v.zero?
p Vector[0, 0].zero?
p v == Vector[1, 2, 3]
p Vector[1, 0].angle_with(Vector[0, 1])
p v.independent?(w)
begin
  v + Vector[1, 2]
rescue ExceptionForMatrix::ErrDimensionMismatch
  puts "ErrDimensionMismatch"
end
