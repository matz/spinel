# Enumerator#slice_after, slice_before, slice_when, chunk_while and chunk with a
# block read their receiver as the consumer asks, so first(n) ends over a
# generator that never finishes.
nat = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
p nat.slice_after(&:even?).first(3)
p nat.slice_before { |x| (x % 3).zero? }.first(3)
p nat.slice_when { |a, b| b % 4 == 0 }.first(2)
p nat.chunk_while { |a, b| b % 4 != 0 }.first(2)
p nat.chunk { |x| x % 3 == 0 }.first(4)
p nat.slice_after { |x| x % 5 == 0 }.take(2)
e = nat.slice_after(&:even?)
p e.next, e.next, e.peek
p nat.slice_after(&:even?).each_with_index.first(2)
p nat.slice_after(&:even?).lazy.map(&:sum).first(3)
p nat.slice_after(&:even?).find { |run| run.sum > 20 }

fin = Enumerator.new { |y| 7.times { |i| y << i } }
p fin.slice_after(&:even?).to_a
p fin.slice_before(&:even?).to_a
p fin.slice_when { |a, b| b % 3 == 0 }.to_a
p fin.chunk_while { |a, b| b % 3 != 0 }.to_a
p fin.chunk { |x| x.odd? }.to_a
p fin.slice_after(&:even?).map(&:size)
p [1, 2, 3, 4, 5].each.slice_after(&:even?).to_a
p [1, 2, 3, 4, 5].each_slice(2).slice_when { |a, b| b.sum > 5 }.to_a
