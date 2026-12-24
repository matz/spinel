l2 = [1, 2]
l2.map!.with_index { |x, i| i == 0 ? :w : x }
p l2
