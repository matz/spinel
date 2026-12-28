$made = Made.new(5)
def made_order(a, b) = a <=> b
def made_same(a, b) = a == b
p made_order($made, Made.new(6)), made_order(1, 2), made_same($made, Made.new(5)), made_same(1, 1)
