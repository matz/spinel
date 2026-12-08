# clear's value leaving a paren, a begin, a method's ensure-guarded body and
# a block: each hands the same table on.
def wipe(n)
  t = Array.new(n) { [] }
  t[0] << 1.5
  t.clear
ensure
  n
end

t = Array.new(ARGV.length + 3) { [] }
3.times { |i| t[i] << i * 2.0 }
u = (1; t.clear)
u << [5.5]
p u, t

v = Array.new(ARGV.length + 2) { [] }
v[0] << 1.0
w = begin
  v.clear
end
w << [2.5]
p w, v

x = wipe(ARGV.size + 2)
x << [3.5]
p x

y = Array.new(ARGV.length + 2) { [] }
y[1] << 4.0
z = [1].map { y.clear }
z[0] << [6.5]
p y, z

# ...and through a local it is written to, whose own value goes on.
def wipe_into(n)
  t = Array.new(n) { [] }
  t[0] << 1.5
  y = t.clear
end

a = Array.new(ARGV.length + 2) { [] }
a[0] << 1.5
b = c = a.clear
b << [7.5]
p b, c, a

d = wipe_into(ARGV.size + 2)
d << [8.5]
p d

e = Array.new(ARGV.length + 2) { [] }
e[0] << 1.5
f = [1].each_with_object([]) { |_i, acc| acc << (g = e.clear) }
f[0] << [9.5]
p f, e
