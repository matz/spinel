# A Range read out of a Hash literal of mixed values, used as an index:
# the read may be a Range, so the index takes the span.
y = { k: 0..1, j: 2 }[:k]
p [10, 20, 30][y]
h = { k: 1..2, j: 0 }
p [10, 20, 30][h[:k]], [10, 20, 30][h[:j]], "abcd"[h[:k]]
p [10, 20, 30][h.fetch(:k)]
x = [0..1, 2][0]
a = [1, 2, 3]
a[{ k: x }[:k]] = 9
p a
b = [1, 2, 3]
b[{ "s" => 1...3, "t" => 0 }["s"]] = [7]
p b
g = { k: 2, j: 0 }
p [10, 20, 30][g[:k]]
