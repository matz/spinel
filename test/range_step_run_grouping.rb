# A run grouping with a block over a finite step; the endless step is refused (test/reject/slice_after_endless_step.rb).
p (1..10).step(2).slice_after { |x| x % 3 == 0 }.to_a
p (1..10).step(3).slice_when { |a, b| b > 5 }.to_a
p (1..10).step(2).chunk_while { |a, b| b - a == 2 && b < 7 }.to_a
p (1..10).step(4).slice_before { |x| x > 4 }.to_a
p (1..).step(2).first(3)
p (1..).step(2).each_slice(2).first(2)
