require "matrix"

# construction
m = Matrix[[1, 2], [3, 4]]
p m
p Matrix.rows([[1, 2, 3], [4, 5, 6]])
p Matrix.columns([[1, 2], [3, 4]])
p Matrix.build(2, 3) { |i, j| i * 10 + j }
p Matrix.identity(3)
p Matrix.I(2)
p Matrix.unit(2)
p Matrix.zero(2, 3)
p Matrix.scalar(2, 5)
p Matrix.diagonal(1, 2, 3)
p Matrix.row_vector([1, 2])
p Matrix.column_vector([1, 2])
p Matrix.empty(0, 2)
p Matrix.hstack(Matrix[[1], [2]], Matrix[[3], [4]])
p Matrix.vstack(Matrix[[1, 2]], Matrix[[3, 4]])

# access
p m[0, 1]
p m[5, 5]
p m.row(1)
p m.column(0)
p m.row_count
p m.column_count
p m.to_a
p m.minor(0, 1, 1, 1)
p m.first_minor(0, 0)
p m.each.to_a
p m.each(:diagonal).to_a
p m.each_with_index.to_a
p m.index(4)
p m.collect { |x| x * x }
p m.transpose
p Matrix[[1, 2, 3], [4, 5, 6]].row_vectors
p Matrix[[1, 2, 3], [4, 5, 6]].column_vectors

# predicates
p m.square?
p Matrix.identity(2).diagonal?
p Matrix[[1, 2], [2, 1]].symmetric?
p Matrix[[0, 1], [-1, 0]].antisymmetric?
p Matrix.zero(2).zero?
p Matrix.empty(0, 0).empty?
p m == Matrix[[1, 2], [3, 4]]
p m.eql?(Matrix[[1.0, 2], [3, 4]])
p m.hash == Matrix[[1, 2], [3, 4]].hash
p Matrix[[1, 0], [2, 3]].lower_triangular?
p Matrix[[1, 5], [0, 3]].lower_triangular?
p Matrix[[1, 5], [0, 3]].upper_triangular?
p Matrix[[1, 0], [2, 3]].upper_triangular?
p Matrix[[1, 2], [3, 4]].diagonal?
