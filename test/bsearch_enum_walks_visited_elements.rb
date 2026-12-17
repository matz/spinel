# A bsearch Enumerator walked by Enumerable (to_a, count, map, first) sees
# the elements a search visits when every answer is nil, as in CRuby;
# next, feed and each with a block still search the whole Array.
e = [1, 2, 3, 4, 5, 6, 7].bsearch
p e.to_a
p e.count
p e.map { |x| x * 2 }
p e.first(2)
p e.include?(4)
p e.select { |x| true }
p e.each_with_index.to_a
p e.min
p e.sort
a = [1, 3, 5, 7, 9, 11]
e = a.bsearch
p e.next
e.feed true
p e.next
p((e.feed(false); e.next))
p((loop { e.next }; :done))
e2 = a.bsearch
p e2.each { |x| x >= 6 }
p e2.to_a, e2.to_a.size, e2.size
p e2.with_index.to_a
p [].bsearch.to_a, [4].bsearch.to_a
s = %w[a b c d].bsearch
p s.to_a, s.each { |x| x >= "c" }
