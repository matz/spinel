# chunk, slice_before and slice_after on an Array a later write makes
# boxed, whose store past the end leaves a nil in the gap: the block's
# parameter takes the nil.
a = [1, 2]
a[3] = 5
p a.chunk { |x| x.nil? ? :n : x.odd? }.to_a
p a.slice_before { |x| x.nil? }.to_a
p a.slice_after { |x| x.nil? }.to_a
b = [1, 2, 4, 5, 7]
a = [a].map { |v| v }[0]
p b.slice_when { |x, y| y != x + 1 }.to_a
