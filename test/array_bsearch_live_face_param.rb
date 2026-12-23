# bsearch and bsearch_index on an Array a later statement rewrites into a
# value of several kinds: the block parameter takes the element unboxed.
w = %w[a b c]
p w.bsearch_index.each { |s| s >= "b" }
p w.bsearch { |s| s >= "b" }
p w.bsearch_index { |s| s >= "c" }
w = [w].map { |v| v }[0]
x = [1, 5, 9]
p x.bsearch_index.each { |v| v >= 4 }
p x.bsearch { |v| v >= 4 }
p x.bsearch.each { |v| v >= 6 }
x = [x].map { |v| v }[0]
f = [1.5, 2.5]
p f.bsearch_index.each { |v| v >= 2.0 }
f = [f].map { |v| v }[0]
