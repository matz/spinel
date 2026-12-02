e = Enumerator.new do |y|
  z = [y, 1][0]
  z.yield(1)
  z << 2
end
p e.to_a

p Enumerator.new { |y| (nil; y).yield(1) }.to_a
p Enumerator.new { |y| (Object.new; y).yield(1, 2) }.to_a
p Enumerator.new { |y| [y][0].yield }.to_a
p Enumerator.new { |y| ys = [y]; ys[0].yield([3, 4]); ys[0].yield("s") }.to_a
p Enumerator.new { |y| a = [5, 6]; [y][0].yield(*a) }.to_a
p Enumerator.new { |y| (nil; y).yield(k: 1) }.to_a
p Enumerator.new { |y| (nil; y).yield(1.5, nil, :sym) }.to_a

g = Enumerator.new do |y|
  w = { k: y }[:k]
  r = w.yield(10)
  w.yield(r)
end
p g.next
p g.next

e2 = Enumerator.new do |y|
  h = [y, 0]
  3.times { |i| h[0].yield(i, i * i) }
end
e2.each { |a, b| p [a, b] }

begin
  [proc { |v| v }, 1][1].yield(2)
rescue NoMethodError => ex
  p ex.message
end
p [proc { |v| v * 2 }, 1][0].yield(21)
p Enumerator.new { |y| [y][0].yield(1) { 2 } }.to_a
p Enumerator.new { |y| [y][0].yield(1, 3) { 2 } }.to_a
def f(v) = v
p Enumerator.new { |y| (nil; y).yield(f(4)) }.to_a
