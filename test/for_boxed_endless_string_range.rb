# `for` over a boxed endless String Range walks it by succ and stops at a
# break, where its members cannot be listed; a block that changes the
# String it is given does not change the walk.
r = ("a"..)
r = nil if ARGV.size > 99
out = []
for t in r
  break if t == "c"
  out << t
end
p out
s = ("y"...)
s = nil if ARGV.size > 99
n = 0
for u in s
  u << "!"
  n += 1
  break if n > 70
end
p u, n
w = (1..)
w = nil if ARGV.size > 99
for i in w
  break if i > 3
end
p i
b = ("b".."d")
b = nil if ARGV.size > 99
for v in b
  print v
end
puts
