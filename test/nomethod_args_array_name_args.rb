def t(tag, x)
  yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
[Object.new, BasicObject.new].each do |o|
  t(1, o) { |x| x.push(1) }
  t(2, o) { |x| x.unshift(1) }
  t(3, o) { |x| x.insert(0, 1) }
  t(4, o) { |x| x.delete_at(0) }
  t(5, o) { |x| x.fill(0) }
  t(6, o) { |x| x.fetch(0) }
  t(7, o) { |x| x.dig(0) }
  t(8, o) { |x| x.assoc(1) }
  t(9, o) { |x| x.take(1) }
  t(10, o) { |x| x.drop(1) }
  t(11, o) { |x| x.each_slice(2) { } }
  t(12, o) { |x| x.each_cons(2) { } }
  t(13, o) { |x| x.zip([1]) }
  t(14, o) { |x| x.product([1]) }
  t(15, o) { |x| x.rotate(1) }
  t(16, o) { |x| x.sample(1) }
  t(17, o) { |x| x.first(2) }
  t(18, o) { |x| x.last(2) }
  t(19, o) { |x| x.concat([1]) }
  t(20, o) { |x| x.include?(1) }
  t(21, o) { |x| x.index(1) }
  t(22, o) { |x| x.join(",") }
  t(23, o) { |x| x.delete(1) }
  t(24, o) { |x| x.count(1) }
  t(25, o) { |x| x.sum(1) }
  t(26, o) { |x| x.min(1) }
  t(27, o) { |x| x.inject(:+) }
  t(28, o) { |x| x.reduce(0) { |a, b| a } }
  t(31, o) { |x| x.values_at(0) }
  t(32, o) { |x| x.at(0) }
  t(33, o) { |x| x.slice(0) }
  t(34, o) { |x| x.flatten(1) }
  t(35, o) { |x| x.combination(1) { } }
  t(36, o) { |x| x.pack("C") }
  t(37, o) { |x| x.push(1, 2) }
  t(38, o) { |x| x.append(1) }
  t(39, o) { |x| x.max(2) }
  t(41, o) { |x| x[0] }
  t(42, o) { |x| x[0] = 1 }
  t(43, o) { |x| x << 1 }
  t(52, o) { |x| x.find_index(1) }
  t(53, o) { |x| x.member?(1) }
  t(56, o) { |x| x.first(1) }
  t(57, o) { |x| x.shift(1) }
  t(58, o) { |x| x.pop(1) }
  t(60, o) { |x| x.delete_if { } }
  n = 2
  t(61, o) { |x| x.push(n, :a) }
  t(62, o) { |x| x.fetch(n) }
end
[Object.new, BasicObject.new].each do |o|
  i = 1
  t(90, o) { |x| x[0] }
  t(91, o) { |x| x[i] }
  t(92, o) { |x| x[1..2] }
  t(93, o) { |x| x[:a] }
  t(94, o) { |x| x["a"] }
end
