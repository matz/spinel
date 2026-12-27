# The Enumerable methods of a Tempfile walk its lines: they raised NoMethodError.
require "tempfile"
def mk = Tempfile.new("foo").tap { |t| t.write("b\na\nb\n"); t.rewind }
def t(n)
  print n, " "
  p yield
end
t(1) { mk.map(&:chomp) }
t(2) { mk.to_a }
t(3) { mk.first }
t(4) { mk.first(2) }
t(5) { mk.sort }
t(6) { mk.count }
t(7) { mk.count("b\n") }
t(8) { mk.inject(:+) }
t(9) { mk.each_slice(2).to_a }
t(10) { mk.each_with_index.to_a }
t(11) { mk.select { |l| l == "a\n" } }
t(12) { mk.each_with_object([]) { |l, a| a << l } }
t(13) { mk.reduce(0) { |a, l| a + l.size } }
t(14) { mk.lazy.map(&:chomp).to_a }
t(15) { mk.group_by(&:size) }
t(16) { mk.include?("a\n") }
t(17) { mk.sum("") }
t(18) { mk.zip([1]) }
t(19) { mk.reverse_each.to_a }
t(20) { mk.to_set.size }
t(21) { mk.min_by(&:size) }
t(22) { mk.tally }
t(23) { mk.each_entry.to_a }
t(24) { mk.find { |l| l =~ /a/ } }
t(26) { x = mk; x.first; x.gets }
t(27) { mk.grep(/a/) }
t(28) { mk.each_with_index.map { |l, i| [i, l] } }
t(29) { [mk, 1].first.map(&:chomp) }
t(30) { mk.partition { |l| l == "a\n" } }
t(31) { mk.each_cons(2).to_a }
t(32) { mk.max(2) }
t(33) { mk.any? }
t(34) { mk.any?(/a/) }
t(35) { mk.to_h { |l| [l, 1] } }
