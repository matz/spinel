# Array#delete(v, &b) and Hash#delete(k, &b): the block, a method's own
# forwarded one or a Proc, answers for a value no entry matched; with no
# block the miss is nil.

def adel(t, x, &b) = t.delete(x, &b)
p adel([3, 1, 2], 3)
p adel([3, 1, 2], 5)
p adel([3, 1, 2], 5) { |x| x * 2 }
p adel(%w[a b], "z") { |x| x + x }
p adel(%w[a b], "a") { |x| x + x }

def hdel(t, x, &b) = t.delete(x, &b)
p hdel({3 => 1}, 3)
p hdel({3 => 1}, 5)
p hdel({3 => 1}, 5) { |k| k * 10 }
p hdel({"a" => 1}, "b") { |k| k.upcase }

pr = proc { |x| [x] }
p([3, 1, 2].delete(7, &pr))
p([3, 1, 2].delete(1, &pr))
p({3 => 1}.delete(7, &pr))
