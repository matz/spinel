def t(tag, x)
  yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
[Object.new, BasicObject.new].each do |o|
  t(1, o) { |x| x.downcase }
  t(2, o) { |x| x.capitalize }
  t(3, o) { |x| x.strip }
  t(4, o) { |x| x.chop }
  t(5, o) { |x| x.chars }
  t(6, o) { |x| x.succ }
  t(7, o) { |x| x.to_sym }
  t(8, o) { |x| x.reverse }
  t(9, o) { |x| x.upcase! }
  t(10, o) { |x| x.codepoints }
  t(11, o) { |x| x.first }
  t(12, o) { |x| x.last }
  t(13, o) { |x| x.pop }
  t(14, o) { |x| x.shift }
  t(15, o) { |x| x.compact }
  t(16, o) { |x| x.flatten }
  t(17, o) { |x| x.uniq }
  t(18, o) { |x| x.sort }
  t(19, o) { |x| x.sum }
  t(20, o) { |x| x.min }
  t(21, o) { |x| x.max }
  t(23, o) { |x| x.count }
  t(24, o) { |x| x.to_a }
  t(25, o) { |x| x.entries }
  t(26, o) { |x| x.each { } }
  t(27, o) { |x| x.map { |y| y } }
  t(28, o) { |x| x.select { |y| y } }
  t(29, o) { |x| x.tally }
  t(30, o) { |x| x.keys }
  t(31, o) { |x| x.values }
  t(32, o) { |x| x.to_h }
  t(33, o) { |x| x.clear }
  t(34, o) { |x| x.each_pair { } }
  t(35, o) { |x| x.transform_values { |y| y } }
  t(36, o) { |x| x.to_i }
  t(37, o) { |x| x.to_f }
  t(38, o) { |x| x.to_r }
  t(39, o) { |x| x.to_c }
  t(40, o) { |x| x.abs }
  t(41, o) { |x| x.floor }
  t(42, o) { |x| x.even? }
  t(43, o) { |x| x.zero? }
  t(44, o) { |x| x.times { } }
  t(45, o) { |x| x.lazy }
  t(46, o) { |x| x.call }
  t(47, o) { |x| x.each_with_index { } }
  t(48, o) { |x| x.reverse_each { } }
  t(50, o) { |x| x.size }
end
