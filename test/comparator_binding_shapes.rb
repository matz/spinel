# The same parameter names compare nilable elements, strings and integers.
# A forwarded block also needs the original slot names in the comparator.
def ordered(xs, &cmp)
  xs.sort(&cmp)
end

values = [3, nil, 1]
p ordered(values) { |a, b| (a || 0) <=> (b || 0) }
p %w[fig apple pear].min { |a, b| a.size <=> b.size }
p [5, 1, 4].max { |a, b| b <=> a }
p [3, 2, 1].sort { |a, b| a <=> b }
