# each_key / each_value on a boxed Hash (its local may later hold another
# type) whose block deletes entries: the walk goes on through the keys
# that remain, as the typed walk does.
s = {a: 1, b: 2, c: 3, d: 4}
s.each_key { |k| s.delete(k) }
p s
t = {a: 1, b: 2, c: 3, d: 4}
vs = []
t.each_value { |v| vs << v; t.delete(:c) if v == 1 }
p vs, t
u = [[1, 2], [3, 4]]
u = u.dup if ARGV.size > 99
w = ARGV.size > 99 ? true : u
w.each { |x| p x }
s = true if ARGV.size > 99
t = 1 if ARGV.size > 99
