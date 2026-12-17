# Kernel#Array of a boxed value that is an Array answers the same object, of
# whatever element kind, as CRuby does: a change through the answer reaches it
a = [1, 2]
a = nil if ARGV.size > 99
Array(a) << 3
p a
b = [1, 2]
b = -1 if ARGV.size > 99
Array(b) << 3
p b
s = ["s"]
s = nil if ARGV.size > 99
Array(s) << "t"
p s
p Array(a).equal?(a)
n = nil
n = [1] if ARGV.size > 99
p Array(n)
h = { k: 1 }
h = nil if ARGV.size > 99
p Array(h)
i = 5
i = "x" if ARGV.size > 99
p Array(i)
r = (1..3)
r = nil if ARGV.size > 99
p Array(r).map { |x| x * 2 }
class T < Array; end
t = T.new([1, 2])
t = -1 if ARGV.size > 99
p Array(t).equal?(t), Array(t).class
