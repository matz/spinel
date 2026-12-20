def t(tag, x)
  yield(x)
  p [tag, :noraise]
rescue NoMethodError => e
  p [tag, e.name, e.args, e.receiver.equal?(x)]
end
n = 4
sep = "-"
[Object.new, BasicObject.new].each do |o|
  t(6, o) { |x| x.chomp("a") }
  t(12, o) { |x| x.start_with?("a") }
  t(13, o) { |x| x.end_with?("a", "b") }
  t(14, o) { |x| x.sub("a", "b") }
  t(15, o) { |x| x.gsub("a", "b") }
  t(16, o) { |x| x.tr("a", "b") }
  t(17, o) { |x| x.center(5) }
  t(18, o) { |x| x.ljust(5, "*") }
  t(19, o) { |x| x.rjust(5) }
  t(27, o) { |x| x.unpack("C") }
  t(28, o) { |x| x.unpack1("C") }
  t(45, o) { |x| x.casecmp("a") }
  t(46, o) { |x| x.casecmp?("a") }
  t(47, o) { |x| x.ljust(3) }
  t(48, o) { |x| x.slice(0, 1) }
  t(52, o) { |x| x.replace("a") }
  t(54, o) { |x| x.partition("a") }
  t(55, o) { |x| x.rpartition("a") }
  t(65, o) { |x| x.crypt("ab") }
  t(67, o) { |x| x.delete_prefix("a") }
  t(68, o) { |x| x.delete_suffix("a") }
  t(75, o) { |x| x.tr_s("a", "b") }
  t(90, o) { |x| x.center(n, sep) }
  t(91, o) { |x| x.start_with?(sep, "b") }
  t(92, o) { |x| x.tr(sep, "+") }
  t(93, o) { |x| x.ljust(n + 1, sep * 2) }
end
