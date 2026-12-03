# An endless String Range held in a value that may also be nil walks its
# members by succ, as the Range itself does: first(n) and take(n) stop at
# n, and each runs until the block breaks out.

q = ("A"...)
q = nil if ARGV.size > 99
p q.first(3)
p q.take(2)
p q.first(0)
p q.first
q.each { |x| break if x > "C"; p x }
r = q.each { |x| break x * 2 if x == "E" }
p r
p q.find { |x| x > "AB" && x.end_with?("C") }

z = ("zy"..)
z = nil if ARGV.size > 99
p z.first(4)
n = 0
z.each { |x| n += 1; break if n == 5 }
p n

b = (.."b")
b = nil if ARGV.size > 99
p((b.first(2) rescue $!))
p((b.take(2) rescue $!))

w = ["a"..."d", 1][0]
p w.first(2)
p w.take(9)
