# With no other operands, yield a singleton tuple for each element.
a = [1, 2]
p a.product { |row| p row }.equal?(a)
p a.product(*[]) { |row| p row }.equal?(a)
p [1, "two"].product { |row| p row }
p [].product { raise "unexpected yield" }

# Operand evaluation precedes the first yield. A changed receiver
# affects the return value, but not the tuples still to be yielded.
b = [1, 2]
p b.product([3], [4]) { |row| p row; b[1] = 9 }

a = [1, 2]
other = [3, 4]
p a.product(other) { |row| p row; a[1] = 9; other[1] = 8 }
p a.product { break :done }
