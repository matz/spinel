# An optional block parameter the body also assigns keeps the values the
# iteration binds and its default, beside what the body writes.
p [["a"], ["b", 2]].rindex { |name, n = 0| n = [nil] if ARGV.size > 99; n == 0 }
p [["a"], ["b", 2]].rindex { |name, n = 0| n = "x" if ARGV.size > 99; n == 0 }
p [["a"], ["b", 2]].index { |name, n = 0| n = [nil] if ARGV.size > 99; n == 0 }

def two = yield(1)
p two { |a, b = 5| b += a; b }
p two { |a, b = "x"| b = b * 2; b }

[1, 2, 3].each { |x, y = 10| y = y + x; print y, " " }
puts
p [[1], [2, 3]].map { |a, b = a| b = b * 10; b }
f = proc { |a, b = 2| b = b * 3; [a, b] }
p f.call(1), f.call(1, 5)
