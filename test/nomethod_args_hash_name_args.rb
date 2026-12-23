def t(tag, x)
  yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
[Object.new, BasicObject.new].each do |o|
  k = :k
  t(1, o) { |x| x.store(1, 2) }
  t(2, o) { |x| x.key?(1) }
  t(3, o) { |x| x.has_key?(k) }
  t(4, o) { |x| x.merge({}) }
  t(5, o) { |x| x.fetch(1, 2) }
  t(6, o) { |x| x.dig(1, 2) }
  t(7, o) { |x| x.key(1) }
  t(8, o) { |x| x.value?(1) }
  t(9, o) { |x| x.has_value?(1) }
  t(10, o) { |x| x.delete(k) }
  t(11, o) { |x| x.values_at(1, 2) }
  t(12, o) { |x| x.fetch_values(1) }
  t(13, o) { |x| x.slice(1) }
  t(14, o) { |x| x.except(1) }
  t(15, o) { |x| x.update({}) }
  t(16, o) { |x| x.merge!({}) }
  t(18, o) { |x| x.assoc(1) }
  t(19, o) { |x| x.include?(k) }
  t(20, o) { |x| x.member?(k) }
  t(29, o) { |x| x.dig(k) }
  t(30, o) { |x| x[k] }
  t(31, o) { |x| x[k] = 1 }
  t(32, o) { |x| x.default(1) }
  v = 3
  t(60, o) { |x| x.merge({k => v}) }
  t(61, o) { |x| x.fetch(k, v) }
end
