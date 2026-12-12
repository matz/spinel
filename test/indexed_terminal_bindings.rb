# The terminal binds an element and an Integer index even when the
# parameter names are shared with an iteration over a different array.
xs = [3, 5, 7]
p xs.each.with_index(4).map { |x, i| x + i }
p %w[a b c].each_with_index.map { |x, i| x + i.to_s }
p xs.each_with_index.select { |x, i| i.even? }
p xs.each_with_index.reject { |x, i| i == 1 }
p xs.each_with_index.count { |x, i| x > i }
p xs.each_with_index.to_a
