rows = Array.new(2) { Array.new(2, 0) }
def put(rows, i, j, v) = (row = rows[i]; row[j] = v)
put(rows, 0, 0, 1)
put(rows, 1, 1, 2.5)
p rows
