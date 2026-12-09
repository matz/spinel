# A table of Float rows that one method walks with each, scaling each row
# with an op-assign, and another reads row by row with `row = t[i]`: the
# table, the builder's return and both parameters stay a table of
# FloatArrays.
def build(n, m)
  Array.new(n) { Array.new(m, 0.5) }
end

def scale!(t, f)
  t.each do |row|
    k = 0
    while k < row.length
      row[k] *= f
      k += 1
    end
  end
  nil
end

def total(t)
  s = 0.0
  i = 0
  while i < t.length
    row = t[i]
    j = 0
    while j < row.length
      s += row[j]
      j += 1
    end
    i += 1
  end
  s
end

t = build(3, 4)
scale!(t, 2.0)
puts total(t)
p t[1]
