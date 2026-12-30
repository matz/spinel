# No other walk here can bring in the stepwise helpers.
h = {a: 1, b: 2}
p h.map.with_index(4).map { |pair, i| h[:b] = 3 if i == 4; [pair, i] }
