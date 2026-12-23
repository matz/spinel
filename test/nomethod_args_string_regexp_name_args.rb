def t(tag, x)
  r = yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
[Object.new, BasicObject.new].each do |o|
  t(1, o) { |x| x.upcase(3) }
  t(11, o) { |x| x.split(",") }
  t(26, o) { |x| x.force_encoding("UTF-8") }
  t(29, o) { |x| x.scan(/a/) }
  t(30, o) { |x| x.match(/a/) }
  t(34, o) { |x| x.count("a") }
  t(49, o) { |x| x.byteslice(0) }
  t(59, o) { |x| x.sub!("a", "b") }
  t(60, o) { |x| x.gsub!("a", "b") }
  t(62, o) { |x| x.encode("UTF-8") }
  t(74, o) { |x| x.squeeze!("a") }
  s = "a"
  t(90, o) { |x| x.split(s, 2) }
  t(91, o) { |x| x.match?(s) }
end
