# each_entry, a blockless each_with_object and a lazy uniq take every value of
# an Enumerator's step, as one Array.
def boxed(r) = [r, 1, nil][0]
steps = Enumerator.new { |y| y.yield 1, 2; y << 3; y.yield 1, 4 }
show = proc { |x| p x }

[steps, [7, 8].each_with_index, { a: 1 }.each_with_index, [[5, 6]], 1..2].each do |r|
  r.each_entry { |x| p x }
  r.each_entry { |*x| p x }
  r.each_entry { |x, y| p [x, y] }
  r.each_entry(&show)
end

[steps, [7, 8].each_with_index, [7, 8], { a: 1 }, 1..2].each do |r|
  e = r.each_with_object([])
  p e.to_a, e.map { |x, m| x }, e.size, e.first
  p e.each { |x, m| m << x }
end

p steps.lazy.uniq { |x| x }.to_a
p [7, 8, 7].each_with_index.lazy.uniq { |x| x }.to_a, [7, 8, 7].each_with_index.lazy.uniq { |x, i| x }.to_a

# a blockless one runs nothing until it is pulled
count = 0
endless = Enumerator.new { |y| loop { y << (count += 1) } }
e = boxed(endless).each_with_object(:memo)
p count, e.first(2), count
