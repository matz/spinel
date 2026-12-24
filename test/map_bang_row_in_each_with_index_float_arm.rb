g = [[1, 2], [3]]
g.each_with_index { |row, i| row.map! { |x| x == 1 ? 2.5 : x } }
p g
