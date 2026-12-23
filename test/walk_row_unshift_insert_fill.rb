t = [[1, 2], [3, 4]]
t.each { |r| r.unshift(1.5) }
p t
u = [[1, 2], [3, 4]]
u.each { |r| r.insert(1, 2.5) }
p u
v = [[1, 2], [3, 4]]
v.each { |r| r.fill(2.5) }
p v
def walk(rows) = rows.each { |r| r.prepend("s") }
w = [[1, 2], [3, 4]]
walk(w)
p w
# more forms (same header outputs: baseline correct, master drops the value):
a1 = [[1, 2], [3, 4]]
a1.reverse_each { |r| r.unshift(1.5) }
p a1
a2 = [[1, 2], [3, 4]]
a2.each { |r| x = r; x.unshift(1.5) }
p a2          # master prints [[1, 2], [3, 4]]: the unshift is lost entirely
