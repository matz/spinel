# A block of two parameters given to then / yield_self / tap, also through
# send with a name known only at run time, takes the yielded value apart.
m = :then
m = :tap if ARGV.size > 99
p(5.send(m) { |a, b| [a, b] })
p("s".__send__(m) { |a, b| [a, b] })
p({ k: 1 }.send(m) { |a, b| [a, b] })
p([[1, 2], 3].send(m) { |a, b| [b, a] })
p(["x", "y"].send(:yield_self) { |a, b| a + b })
[7, 8].send(:tap) { |a, b| p [a, b] }
[7, 8].tap { |a, b| p [b, a] }
t = :tap
p([9, 10].__send__(t) { |a, b| p [a + b] })
p(5.then { |a, b| [a, b] })
p([1.5, 2].then { |a, b| [b, a] })
mid = :yield_self
p([3, 4].__send__(mid) { |a, b| [b, a] })
