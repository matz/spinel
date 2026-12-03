# A real proc handed with & to an Array iterator runs as a literal block
# does, on every iterator row: the ones the forward used to leave in their
# `&` form (uniq, rindex, the comparators, the run iterators) included.
def show(r) = r.is_a?(Enumerator) ? [:enum, r.to_a] : r

a = [3, 1, 2, 3]
odd = proc { |x| x.odd? }
half = proc { |x| x % 2 }
three = proc { |x| x == 3 }
p a.uniq(&half)
b = a.dup
p b.uniq!(&half)
p b
p a.rindex(&three)
p a.index(&three)
p show(a.chunk_while(&proc { |x, y| y == x + 1 }))
p show(a.slice_when(&proc { |x, y| y < x }))
p show(a.chunk(&odd))
runs = []
a.combination(2, &proc { |c| runs << c })
p runs
runs = []
[1, 2, 3].permutation(2, &proc { |c| runs << c })
p runs
runs = []
[1, 2].repeated_combination(2, &proc { |c| runs << c })
p runs

# a method's own block forwarded to map!, where every call hands it one
def double_all(xs, &blk) = xs.map!(&blk)
twice = proc { |x| x * 2 }
p double_all([1, 2], &twice)
p double_all([5]) { |x| x + 1 }
