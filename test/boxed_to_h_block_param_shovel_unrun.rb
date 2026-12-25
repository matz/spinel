# to_h with a block on a boxed Array, whose block appends to its
# parameter on a branch that never runs: the parameter is the element.
y = [[1, 2, 3], 1][0]
p y.to_h { |e| while ARGV.size > 99 do e << -0.0; break end; [e, e * 2] }
p y.to_h { |e| e << 1 if ARGV.size > 99; [e, e + 1] }
h = [{ "a" => [1] }, 1][0]
p h.to_h { |k, v| v << 2 if ARGV.size > 99; [k.upcase, v] }
z = [[[1, 2], [3, 4]], 1][0]
p z.to_h { |pair| pair << 9 if ARGV.size > 99; pair }
