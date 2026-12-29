# A chain with uniq, compact or with_index kept in a local runs no block until it
# is forced, and then only as far as it is asked.
log = []
r = [1, 1, 2, nil].lazy.uniq { |x| log << x; x }
p r, log
p r.to_a, log
c = [1, nil, 2].lazy.map { |x| log << :m; x }.compact
p c.class, log.size
p c.first, log.size
w = %w[a b c].lazy.with_index(1).map { |s, i| s * i }
p w.first(2), w.to_a, w.include?("ccc")
def rows(a) = a.lazy.each_with_index.reject { |x, i| i == 0 }.map { |x, i| x }
p rows([5, 6, 7]).first(1), rows([5, 6, 7]).sum
p [3, 4].lazy.with_index.to_a, [3, 4].lazy.with_index { |x, i| p i }.map { |x| x * 2 }.first(1)
[3, 4].lazy.with_index { |x, i| p [x, i] }
z = [1, 2].lazy.zip([3, 4])
p z.to_a
log = []
r = [1, 2].lazy.with_index { |x, i| log << x; x * 10 }
p r.class, log
p r.to_a, log
log = []
r = [1, 2].lazy.each_with_index.map { |x, i| log << x; x * i }
p r.class, log
p r.to_a, log
