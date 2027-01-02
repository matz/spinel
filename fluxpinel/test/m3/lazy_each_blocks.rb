l = [3, 1, 2].lazy

# with a block, each_with_index, each_slice and each_cons run it at once
p l.each_with_index { |x, i| p [x, i] }
p l.each_slice(2) { |x| p x }.equal?(l)
p l.each_cons(2) { |x| p x }.equal?(l)

m = l.map { |x| p x; x + 1 }
p m.each_with_index { |x, i| p [x, i] }
p m.each_slice(2) { |x| p x }.equal?(m)
p m.each_cons(2) { |x| p x }.equal?(m)
p l.select(&:odd?).each_slice(5) { |x| p x }.size

# the value after each stage
p l.each_slice(2).each_with_index { }.equal?(l), l.each_slice(2).each { }.equal?(l)
p l.each_cons(2).each_with_index { }.equal?(l), l.each_cons(2).each { }.equal?(l)
p l.chunk_while { |a, b| a < b }.each_with_index { }, l.chunk_while { |a, b| a < b }.each { }
p l.slice_when { |a, b| a < b }.each_with_index { }, l.slice_when { |a, b| a < b }.each { }

# a break and a return leave the call
p l.each_with_index { |x, i| break [x, i] if i == 1 }
p (1..).lazy.each_slice(2) { |x| break x if x[0] > 4 }
p (1..).lazy.map { |x| x * 2 }.each_cons(3) { |x| break x }

def leave(l) = l.each_with_index { |x, i| return [:left, x, i] }
p leave(l)

# several values and Arrays
pairs = { a: 1, b: 2 }.lazy
pairs.each_with_index { |(k, v), i| p [k, v, i] }
pairs.each_slice(1) { |x| p x }
e = Enumerator.new { |y| y.yield 1, 2; y << 3; :done }.lazy
p e.each_with_index { |x, i| p [x, i] }
e.each_cons(2) { |x| p x }

# the size is checked first
[:each_slice, :each_cons].each do |name|
  l.public_send(name, 0) { p :never }
rescue ArgumentError => e
  p e.message
end

# with no block, a Lazy
p l.each_with_index.to_a
p l.each_slice(2), l.each_slice(2).to_a
p l.each_cons(2), l.each_cons(2).to_a
p l.with_index { |x, i| p [x, i] }.to_a
