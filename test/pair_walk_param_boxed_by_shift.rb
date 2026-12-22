# A block taking each pair apart whose parameter is boxed by a use of
# another kind (`i << 2.5` on a branch that never runs) takes its element
# boxed, over reverse_each and each, over pairs and over Integer rows.
[[1, 0]].reverse_each { |x, i| i << 2.5 if ARGV.size > 99; p i }
[[1, 0], [2, 3]].reverse_each { |x, i| i << 2.5 if ARGV.size > 99; p [x, i] }
[[1.5, 0.5]].reverse_each { |x, f| f << 2 if ARGV.size > 99; p f }
[[4, 5]].each { |x, i| i << 2.5 if ARGV.size > 99; p i }
rows = [[1, 2], [3, 4]]
rows.each { |a, b| b << 2.5 if ARGV.size > 99; p a + b }
rows.reverse_each { |a, b| a << 2.5 if ARGV.size > 99; p a * b }
p [[7, 8]].reverse_each { |x, i| i << 1.5 if ARGV.size > 99 }
