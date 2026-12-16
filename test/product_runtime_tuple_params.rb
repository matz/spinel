# The same block shape must work for every length of the operand list.
ops = [[3, 4]]
[1, 2].product(*ops) { |x, y| p [x, y] }
[1].product(*ops) { |x, y, z| p [x, y, z] }
[1].product(*ops, [:last]) { |x, y, z| p [x, y, z] }
empty = []
[1].product(*empty) { |x, y| p [x, y] }
[1].product(*ops) { |x,| p x }
[1].product(*ops) { |tuple| p tuple }
