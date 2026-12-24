o = Array.new(2) { [0, 0] }
rows = o.select { |r| true }
rows[0][0] = 1.5
p o
