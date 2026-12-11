# chunk_while and slice_when on an Integer Range answer the Enumerator an
# Array's does, which size, with_index and each_with_index read
p((1..7).chunk_while { |a, b| a < b }.size)
p((1..7).slice_when { |a, b| a > b }.each_with_index.to_a)
p((1..7).chunk_while { |a, b| a < b }.with_index.to_a)
p((1...8).slice_when { |a, b| a.odd? }.with_index.map { |r, i| [i, r.sum] })
p((1..6).chunk_while { |a, b| b == a + 1 && a != 3 }.each_with_index.map { |r, i| r.size * i })
r = (1..5)
e = r.slice_when { |a, b| b.odd? }
p e.size
p e.to_a
p e.with_index(1).to_a
