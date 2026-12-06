def show(v) = v
show("s") if ARGV.size > 99

x = [1, 2]
x = nil if ARGV.size > 99
p x.inject(0) { |s, e| s + show(e) }
p x.reduce(10) { |s, e| s + show(e) }
p x.each_with_object([]) { |e, a| show(a) }

h = {a: 1}
h = nil if ARGV.size > 99
p h.inject(0) { |s, (k, v)| s + show(v) }

r = (1..2)
r = nil if ARGV.size > 99
p r.inject(0) { |s, e| s + show(e) }

def total(a) = a.inject(0) { |s, e| s + show(e) }
total("x") if ARGV.size > 99
p total([1, 2])
