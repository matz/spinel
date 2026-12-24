# A builtin that hands its block every value of an Enumerator's step (count,
# any?, find_index, flat_map ...), walking a receiver known only at run
# time, gives a one-parameter block the first value of a step that yielded
# several, and a block of two parameters each value, also where the
# program's block is called as a Proc.
g = Enumerator.new { |y| y.yield(1, 2); y << 3 }
a = g.to_a[0]
h = Enumerator.new { |y| y.yield(a); y.yield(5, 6); y.yield }
b = [h, 0][0]
p b.count { |x| x.is_a?(Array) }
p b.count { |x| x == 5 }
p b.any? { |x| x == 6 }
p b.all? { |x| !x.nil? }
p b.none? { |x| x == 6 }
p b.one? { |x| x == 5 }
p b.find_index { |x| x == 5 }
p b.take_while { |x| !x.nil? }
p b.flat_map { |x| [x] }
p b.filter_map { |x| x }
p b.count { |x, y| y == 6 }
k = Enumerator.new { |y| y.yield(*[a]) }
p k.map { |x| x = Struct.new(:a).new(1) if ARGV.size > 99; x }
