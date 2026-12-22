# A stateful stage over a finite source splices the lazy call out, so the
# stage reads the source directly; with_index keeps an enumerator receiver.
a = [1, 2, 2, 3, 1]
p a.lazy.uniq.to_a
p [1, nil, 2, nil].lazy.compact.to_a
p [1, 2, 3].lazy.zip([4, 5]).to_a
p [1, 2, 4, 5, 9].lazy.chunk_while { |x, y| y - x == 1 }.to_a
p [1, 2, 4, 5].lazy.slice_when { |x, y| y - x > 1 }.to_a
p a.lazy.with_index.map { |v, i| v + i }.to_a
p a.lazy.each_with_index.map { |v, i| v * i }.to_a
p a.lazy.uniq.each { |v| print v, " " }
p [3, 1, 3].lazy.uniq.to_a + [2, 2].lazy.uniq.to_a
