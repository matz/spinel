# The block parameter of repeated_permutation and repeated_combination
# holds the receiver's sub-array, also where the block may write another
# kind of value to it.
r = []
[1, 2].repeated_permutation(2) { |x| x = "s" if ARGV.size > 99; r << x }
p r
q = []
[1, 2].repeated_combination(2) { |x| x = "s" if ARGV.size > 99; q << x }
p q
s = 0
[1, 2, 3].repeated_combination(2) { |a, b| s += a * b }
p s
t = []
["a", "b"].repeated_permutation(2) { |a, b| t << a + b }
p t
u = []
[1.5, 2.5].repeated_combination(1) { |x| u << x.sum }
p u
w = []
[1, 2].repeated_permutation(2) { |x, *rest| w << [x, rest] }
p w
