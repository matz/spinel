# The same with a table of Integer rows built at the top level, and a
# single op-assign through the row: the table and both parameters stay a
# table of IntArrays.
def bump!(t, d)
  t.each do |row|
    row[0] += d
  end
  nil
end

def widths(t)
  s = 0
  i = 0
  while i < t.length
    row = t[i]
    s += row.length + row[0]
    i += 1
  end
  s
end

t = Array.new(3) { Array.new(4, 1) }
bump!(t, 5)
puts widths(t)
p t[2]
