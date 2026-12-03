require "matrix"
# eigenvalue and LUP decompositions over Integer, Float and Complex results,
# and ** with a non-integer exponent (through the eigensystem)
m = Matrix[[1, 2], [2, 1]]
e = m.eigen
p e.eigenvalues.map { |x| x.round(10) }
p e.eigenvector_matrix.round(10)
p Matrix[[2.0]].eigen.eigenvalues
p Matrix[[1, 2], [3, 4]].eigen.eigenvalues.map { |x| x.round(6) }
p Matrix[[0, -1], [1, 0]].eigen.eigenvalues
p Matrix[[2]].lup.solve(Matrix[[1]])
p Matrix[[2]].lup.solve(Vector[1])
p Matrix[[2, 1], [1, 3]].lup.solve(Vector[1, 2])
p (Matrix[[4, 0], [0, 4]] ** 0.5).round(10)
