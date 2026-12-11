# chunk_while / slice_when with a block that takes fewer than two
# parameters: the block still runs once per adjacent pair.
p [1, 2, 3].chunk_while { true }.to_a
p [1, 2, 3].slice_when { false }.to_a
p [1, 2, 4].chunk_while { |a| a < 2 }.to_a
p [1, 2, 4].slice_when { |a| a > 1 }.to_a
p (1..3).chunk_while { true }.to_a
p (1..3).slice_when { false }.to_a
p (1..4).chunk_while { |a| a.odd? }.to_a
p %w[a b c].slice_when { |a| a == "b" }.to_a
p [1, "x", 2.0].chunk_while { false }.to_a
p [1, 2, 3].chunk_while { true }.size
[1, 2, 3].chunk_while { true }.each { |r| p r }
p [1, 2, 3].slice_when { false }.map { |r| r.sum }
p (1..3).slice_when { |a| a == 2 }.map { |r| r.size }
e = [1, 2, 3].chunk_while { true }
p e.to_a
p e.next
