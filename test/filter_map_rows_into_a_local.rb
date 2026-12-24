# A block whose value is a row, gathered by a method that takes its local's
# kind for its return, assigned to a local.
rest = [1, 2].filter_map { |*a, b| [a, b] }
p rest

pair = [1].filter_map { |*a, b| [a, 2] }
p pair

named = [1, 2].filter_map { |x| a = []; [a, x] }
p named

strings = ["x"].filter_map { |*a, b| [a, b] }
p strings

span = (1..3).filter_map { |*a, b| b > 1 && [a, b] }
p span

p [1, 2].filter_map { |*a, b| [a, b] }

# the rows' splat is an Array, so the blocks on the local read them so
def rows = [1, 2].filter_map { |*a, b| [a, b] }
r = rows
p r.map { |x| x.size }
p r.each_with_index { |x, i| p i }.size
r.each { |x| p x }
p r.sum([]), r.count { |x| x }, r.min_by { |x| x[1] }, r.group_by { |x| x[1] }, r[1][0]
