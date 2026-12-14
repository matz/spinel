# A blockless Array#bsearch_index and #chunk answer an Enumerator that runs
# the method with the block its each is given; each_entry's inspects by its name.
a = [1, 3, 5, 7]
e2 = a.bsearch_index
p e2.class, e2.inspect, e2.size
p e2.each { |x| x >= 5 }
p a.bsearch_index.each { |x| 5 <=> x }
p a.bsearch_index.each { |x| x >= 9 }, a.bsearch_index.each { |x| 0 <=> x }
p [].bsearch_index.each { |x| true }
c = a.chunk
p c.class, c.size, c.inspect
p c.each { |x| x > 3 }.to_a
p c.each { |x| x > 3 }.class
p a.chunk.each { |x| x > 3 ? :big : nil }.to_a
p a.chunk.each { |x| x == 3 ? :_separator : x > 3 }.to_a
p a.chunk.each { |x| x == 3 ? :_alone : true }.to_a
p a.chunk.each { |x| x.odd? }.map { |k, run| [k, run.sum] }
begin
  c.each { |x| :_other }.to_a
rescue RuntimeError => e
  p e.message
end
w = %w[apple avocado banana blueberry cherry]
p w.chunk.each { |s| s[0] }.to_a
p w.bsearch_index.each { |s| s >= "b" }

b = [1, 2, 3]
e = b.each_entry
p e.inspect, e.size, e.to_a, e.next, e.first(2)
p e.each { |x| x }, e.map { |x| x * 2 }, e.with_index.to_a, e.with_index(1).map { |x, i| x * i }
p e.with_index { |x, i| x }
p e.each_slice(2).to_a, e.select(&:odd?), e.include?(2), e.lazy.map { |x| x + 1 }.first(2)
p b.each_entry.with_index.inspect, b.each_entry.each_with_index.to_a
e2 = b.each_entry
p e2.next, e2.peek, e2.next, e2.next
p((e2.next rescue $!.class))
e2.rewind
p e2.next
