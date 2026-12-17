# The value of a method that answers `table.each { |row| yield(row) }`,
# called with a table of rows held in a local, is that table.
def each_row(table)
  table.each { |row| yield(row) }
end
short = [[1, 2], [4, 5]]
x = each_row(short) { |a| a }
p x
p x.equal?(short)
x[0] << 3
p short
def each_pair_row(table)
  table.each { |row| yield(*row) }
end
ragged = [[1, 2], [4]]
y = each_pair_row(ragged) { |a, b| b }
p y
z = each_row([[7], [8, 9]]) { |r| r.sum }
p z
