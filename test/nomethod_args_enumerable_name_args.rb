def t(tag, x)
  yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
[Object.new, BasicObject.new].each do |o|
  k = :k
  t(26, o) { |x| x.any?(1) }
  t(27, o) { |x| x.all?(1) }
  t(28, o) { |x| x.none?(1) }
  t(46, o) { |x| x.entries(1) }
  t(51, o) { |x| x.one?(k) }
  t(52, o) { |x| x.each_with_index(k) }
  t(53, o) { |x| x.to_a(1) }
  t(54, o) { |x| x.reject(1) }
  t(55, o) { |x| x.partition(1) }
  t(56, o) { |x| x.to_h(k) }
end
