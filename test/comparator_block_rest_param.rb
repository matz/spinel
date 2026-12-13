# A comparator block of sort, sort!, min, max, min(n), max(n) and minmax
# whose parameters gather the pair into a rest (`|*b|`, `|x, *y|`) is
# handed both values it compares, on an Array, a Range, a Hash and an
# Enumerator.

a = [3, 1, 2]
p a.min { |*b| b[0] <=> b[1] }
p a.max { |*b| b[0] <=> b[1] }
p a.sort { |*b| b[0] <=> b[1] }
p a.min(2) { |*b| b[0] <=> b[1] }
p a.max(2) { |*b| b[0] <=> b[1] }
p a.minmax { |*b| b[0] <=> b[1] }
p a.dup.sort! { |*b| b[0] <=> b[1] }
p a.sort { |x, *y| x <=> y[0] }
p a.sort { |x, *y| y.size }
p a.sort { |x, y, *z| z.empty? ? y <=> x : 0 }
p a.sort { |*b, z| z <=> b[0] }

log = []
a.min { |*b| log << b; b[0] <=> b[1] }
p log

p (1..3).min { |*b| b[1] <=> b[0] }
p (1..3).max { |*b| b[1] <=> b[0] }
p (1..3).sort { |*b| b[1] <=> b[0] }
p({a: 2, b: 1}.min { |*b| b[0][1] <=> b[1][1] })
p({a: 2, b: 1}.sort { |*b| b[0][1] <=> b[1][1] })
p a.each.min { |*b| b[0] <=> b[1] }
p a.each.sort { |*b| b[1] <=> b[0] }

words = %w[pear fig banana kiwis]
p words.sort { |*w| w[0].size <=> w[1].size }
p words.max { |*w| w[0].size <=> w[1].size }
p words.min(2) { |s, *t| s.size <=> t[0].size }
