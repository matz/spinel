# The run groupings with a block over an endless Range read it as the
# consumer asks, so first(n) ends.
p (1..).slice_after { |x| x % 3 == 0 }.first(2)
p (1..).slice_before { |x| x % 3 == 0 }.first(3)
p (1..).slice_when { |a, b| b % 3 == 0 }.first(2)
p (1..).chunk_while { |a, b| b % 3 != 0 }.first(2)
p (1..).chunk { |x| x % 3 == 0 }.first(3)
p (10..).slice_after(&:even?).first(2)
e = (1..).slice_after { |x| x % 2 == 0 }
p e.next, e.next, e.peek
p (1..).slice_after { |x| x % 4 == 0 }.each_with_index.first(2)
p (1..).slice_when { |a, b| b % 5 == 0 }.find { |run| run.sum > 20 }
p (1..).slice_after { |x| x % 2 == 0 }.lazy.map(&:sum).first(3)
p (1..7).slice_after(&:even?).to_a
p (1..7).slice_when { |a, b| b % 3 == 0 }.to_a
p (1...8).chunk_while { |a, b| b % 3 != 0 }.to_a

held = (1..)
p held.slice_after { |x| x % 3 == 0 }.first(2)
p held.slice_before { |x| x % 3 == 0 }.first(2)
p held.slice_when { |a, b| b % 3 == 0 }.first(2)
p held.chunk_while { |a, b| b % 3 != 0 }.first(2)
p held.chunk { |x| x % 3 == 0 }.first(2)
bounded = (1..7)
p bounded.slice_after(&:even?).to_a, bounded.slice_before(&:even?).to_a
p bounded.slice_when { |a, b| b % 3 == 0 }.to_a, bounded.chunk(&:odd?).to_a.size
