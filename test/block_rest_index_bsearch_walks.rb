# A block whose parameters gather into a rest (`|*v|`, `|a, *v|`) takes
# each element as the one value yielded: the index walks, the binary
# searches and a boxed receiver's seedless inject bound nothing to the
# rest, and its reads were nil
ints = [3, 1, 2]
p ints.rindex { |*v| v[0] > 1 }
p ints.index { |*v| v[0] > 2 }
p ints.rindex { |a, *v| a == 1 && v.empty? }
p [1.5, 2.5].rindex { |*v| v[0] > 1 }
p %w[a bb].rindex { |*v| v[0].size > 1 }
p [1, 2, 3].bsearch_index { |*v| v[0] >= 2 }
p [1.0, 2.5].bsearch_index { |*v| v[0] >= 2 }

box = ARGV.size > 99 ? "s" : [3, 1, 2]
p box.rindex { |*v| v[0] > 1 }
p box.index { |*v| v[0] > 2 }
p box.rindex { |a, *v| [a, v] == [1, []] }
pairs = ARGV.size > 99 ? "s" : [[1, 2], [3, 4]]
p pairs.rindex { |a, *v| a == 1 && v == [2] }
p pairs.index { |*v| v == [[3, 4]] }
sorted = ARGV.size > 99 ? "s" : [1, 2, 3]
p sorted.bsearch_index { |*v| v[0] >= 2 }
p sorted.bsearch { |*v| v[0] >= 2 }
p box.inject { |*v| v[0] + v[1] }
