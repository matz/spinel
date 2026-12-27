# proc(&s) keeps the Symbol it was made from: one made at each pass of a loop,
# or from a variable written again after it.
syms = [:upcase, nil, :size, :reverse]
h = { a: :upcase, b: :size, c: lambda { |x| x * 2 } }
i = 0
ps = []
while i < 4
  ps << proc(&syms[i]) if syms[i]
  i += 1
end
p ps.map { |q| q.call("ab") }
qs = []
%i[a b c].each { |k| qs << proc(&h[k]) }
p qs.map { |q| q.call("ab") }, qs.map(&:arity)
i = 0
rs = []
while i < 4
  v = syms[i]
  rs << proc(&v) if v
  i += 1
end
p rs.map { |q| q.call("ab") }
def mk(h, k) = proc(&h[k])
p mk(h, :a).call("x"), mk(h, :b).call("xyz"), mk(h, :c).call("x")

names = %w[upcase size reverse]
ps = []
i = 0
while i < 3
  s = names[i].to_sym
  ps << proc(&s)
  i += 1
end
p ps.map { |q| q.call("ab") }, ps.map(&:lambda?)
syms = %i[upcase size reverse]
ps = []
i = 0
while i < 3
  s = syms[i]
  ps << Proc.new(&s)
  i += 1
end
p ps.map { |q| q.call("ab") }
t = :upcase
a = proc(&t)
t = :reverse
b = proc(&t)
p a.call("ab"), b.call("ab")
ops = [:+, :-, :*]
fs = []
i = 0
until i == 3
  fs << proc(&ops[i])
  i += 1
end
p fs.map { |f| f.call(6, 2) }
class T
  attr_accessor :s
  def go = proc(&@s)
end
o = T.new
o.s = :upcase
x = o.go
o.s = :size
p x.call("ab"), o.go.call("ab"), proc(&o.s).call("abc")

# the other loops
syms2 = [:upcase, :size, :reverse]
h = { 0 => :upcase, 1 => :size, 2 => :reverse }
ps = []
i = 0
loop do
  break if i == 3
  ps << proc(&syms2[i])
  i += 1
end
p ps.map { |q| q.call("ab") }
ps = []
for k in 0..2
  ps << proc(&h[k])
end
p ps.map { |q| q.call("ab") }
ps = []
i = 0
begin
  ps << proc(&syms2[i])
  i += 1
end while i < 3
p ps.map { |q| q.call("ab") }
ps = []
i = 0
begin
  t = syms2[i]
  ps << lambda(&t)
  i += 1
end until i == 3
p ps.map { |q| q.call("ab") }
ps = []
3.times { |j| ps << proc(&syms2[j]) }
p ps.map { |q| q.call("ab") }
ps = []
3.times do |j|
  u = syms2[j]
  ps << Proc.new(&u)
end
p ps.map { |q| q.call("ab") }
ps = []
i = 0
until i == 3
  v = h[i]
  ps << proc(&v)
  i += 1
end
p ps.map { |q| q.call("ab") }
