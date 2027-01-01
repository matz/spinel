# A store of another kind into a row of a table (`t[i] << 0.5`) that never
# runs: the program runs, and its rows are what they were.
def keep(rows)
  rows[0] << 0.5 if rows.size > 5
  rows[1][0] = "x" if rows.size > 5
  rows
end
m = [1, 2].map { |i| ("a" * i).bytes }
p keep(m)

def set(rows)
  rows[1][0] = 0.25
  rows
end
n = [1, 2].map { |i| ("b" * i).bytes }
p set(n)
