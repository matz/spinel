# `recv.inject(*args)` where recv is a value of any class (an element of
# a rest parameter): how many arguments the splat gives is known only at
# run time, as for an Array receiver. The fold took the splat itself as
# its seed, and the C did not compile.
def fold(*r, &b) = r[0].reduce(*r[1..], &b)
def fold_op(*r) = r[0].inject(*r[1..])

xs = [[1, 2, 3], {a: 1}, 1..4]
p fold(xs[0], 10) { |s, x| s + x }
p fold(xs[0]) { |s, x| s + x }
p fold(xs[2], 100) { |s, x| s + x }
p fold(xs[1], []) { |s, kv| s + kv }
p fold_op(xs[0], :*)
p fold_op(xs[0], 2, :*)
p fold_op(xs[2], :+)
begin
  fold_op(xs[0], 1, 2, 3)
rescue ArgumentError => e
  p e.message
end
