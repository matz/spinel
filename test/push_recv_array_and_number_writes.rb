# `<<` on a local written both an Array and a number is the Array's push
# where the Array is there, and its value is evidence for it
b = [1]
b << b
b = 5 if ARGV.size > 99
p b.size
b = [1]
v = [2]
v = 5 if ARGV.size > 99
b << v
p b
c = [1]
c << 3
c = 5 if ARGV.size > 99
p c
x = 1
x = [1] if ARGV.size > 99
p(x << 3)
y = [2]
y = 4 if ARGV.size > 99
p(y << 5)
z = 6
z = [] if ARGV.size > 99
p(z << 1)
