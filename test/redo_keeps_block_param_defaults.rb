# A `redo` re-runs the block's body with its parameters as the body left
# them: an optional parameter's default, a keyword's default and the values
# a yielded Array spreads into are not bound again.
n = 0
[[1]].each { |a, b = 7| b += 1; n += 1; redo if n < 3; p b }
n = 0
[1].each { |a, b = 7| b += 1; n += 1; redo if n < 2; p [a, b] }
n = 0
[1].each { |a, k: 5| k += 1; n += 1; redo if n < 3; p k }
n = 0
{x: 1}.each { |k, v, z = 3| z += v; n += 1; redo if n < 3; p [k, v, z] }
n = 0
[[1, 2]].each { |a, (b, c), d = 4| d += 1; n += 1; redo if n < 3; p [a, b, c, d] }
n = 0
[[1, 2], [3, 4]].each { |a, b = 0, *r| b += 1; r << b; n += 1; redo if n == 1; p [a, b, r] }
n = 0
x = [1].each_with_index.map { |(a, b), c = 9| c += 1; n += 1; redo if n < 2; [a, b, c] }
p x
n = 0
y = [[2, 3]].map { |a, b = 7| a += 10; n += 1; redo if n < 3; [a, b] }
p y
def m; yield 1; end
n = 0
m { |a, b = 7| b += 1; n += 1; redo if n < 3; p b }
