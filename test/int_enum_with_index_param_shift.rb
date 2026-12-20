# `<<` on a block parameter of with_index, each_with_index or with_object
# over an Integer counting enumerator (times, upto, downto, step) is the
# Integer's shift: the parameters are Integers, never Arrays, also where
# the `<<` does not run.
4.times.with_index { |x, i| p(x << 1) }
p 4.times.with_index.map { |x, i| x << 1 }
3.upto(5).with_index(10) { |x, i| p(x << 1) }
4.times.with_index { |x, i| p(i << 1) }
4.times.with_index { |x, i| (x << 1) if ARGV.size > 99; p x }
3.upto(5).with_index(10) { |x, i| (x << ["a"]) if ARGV.size > 99; p x }
3.step(5).with_index(10) { |x, i| (x << 1) if ARGV.size > 99; p x }
5.downto(3).with_index { |x, i| p(x << i) }
p 3.times.with_object([]) { |x, m| m << (x << 2) }
p [[1], [2]].each.with_index.map { |a, i| a << i }
p 3.times.with_index(1).map { |x, i| (x << i) + 1 }
p 3.times.with_index.select { |x, i| (x << 1) > i }
1.upto(3).each_with_index { |x, i| p(x << i, i << x) }
r = 4.times.with_index { |x, i| x << 1 }
p r
