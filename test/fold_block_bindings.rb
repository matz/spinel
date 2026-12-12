# The same parameter names alternate between scalar and boxed folds.
# An inner fold also reads the outer accumulator in a call argument.
def keep(value) = value
xs = [2, 3, 5]
p xs.reduce(0) { |a, x| a + keep(x) }
p xs.each.with_index(2).inject(0) { |a, (x, i)| a + keep(x) * i }
p xs.each_with_index.reduce(0) { |a, pair| a + keep(pair[0]) + pair[1] }
p xs.reduce([]) { |a, x| a << keep(x) }
p xs.reduce(1) { |a, x| [x].inject(0) { |b, y| b + y * keep(a) } }
p xs.each_with_index.inject(0.5) { |a, (x, i)| a + x + i }
