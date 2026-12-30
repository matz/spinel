# A proc's keyword with an Integer default whose variable may hold nil: the
# default, the value given, and nil written or given.
pr = proc { |a, k: 1| k = nil if a > 1; [a, k] }
p pr.call(1), pr.call(2), pr.call(1, k: 5), pr.call(1, k: nil)
la = lambda { |k: 1| k = nil if k == 3; k }
p la.call, la.call(k: 3), la.call(k: 4)
def run(r, n) = r.send(n) { |a, k: 1| k = nil if a == 2; [a, k] }
[[1, 2], (1..2), { a: 1 }.each_value].each { |r| p run(r, %i[map flat_map][ARGV.size]) }
def held(&b) = b
b = held { |a, k: 7| k = nil unless a; k.nil? ? :none : k + 1 }
p b.call(true), b.call(false), b.call(true, k: 1)
