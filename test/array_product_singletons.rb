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

operands = []
operands << [3, 4]
p [1, 2].product(*operands) { |row| p row }

lists = [[3], [4]]
p [1, 2].product(*lists, (lists[1] = [8]; [9]))
p [1, 2].product(*lists, (lists[1] = [7]; [9])) { |v| p v }
begin
  [1, 2].product(*1) { |row| p row }
rescue TypeError => e
  p e.message
end

# One tuple is yielded. A lone rest parameter collects it whole,
# while multiple parameters destructure it before defaults are applied.
a = [1, 2]
p a.product { |*xs| p xs }
p a.product { |x, y = :default| p [x, y] }
p a.product { |first, *rest, last| p [first, rest, last] }
p a.product { |*xs| break xs }
p a.product { |x = 99, *rest| p [x, rest] }
p a.product(*[]) { |*xs| p xs }
p a.product(*operands) { |x, *rest, y| p [x, rest, y] }

def products(a, *args, &block)
  a.product(*args, &block)
end

p products([1, 2], [3]) { |x, *r| p [x, r] }
p products([1, 2], [3])
