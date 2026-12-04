# Hash#uniq and reverse_each handed a block as `&b` (a method's own, maybe
# none, or a Proc): they run over the [key, value] pairs, the block taking
# each pair; with none, uniq answers the pairs and reverse_each an
# Enumerator.

def un(t, &b) = t.uniq(&b)
p un({1 => 2, 3 => 2})
p(un({1 => 2, 3 => 2}) { |k, v| v })
p(un({1 => 2, 3 => 2}) { |pair| pair[0] })

def rev(t, &b) = t.reverse_each(&b)
p(rev({1 => 2, 3 => 4}) { |k, v| print k, v, " " })
p rev({1 => 2}).class

pr = proc { |k, v| v }
p({1 => 2, 3 => 2}.uniq(&pr))

def fwd_uniq(t, *a, &b) = t.uniq(*a, &b)
p fwd_uniq({1 => 2, 3 => 2})
p(fwd_uniq({1 => 2, 3 => 2}) { |k, v| v })
