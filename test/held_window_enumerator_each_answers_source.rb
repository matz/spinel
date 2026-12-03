# each with a block on a window Enumerator held in a local answers what the
# window's block form answers, the receiver it regroups, as it does chained.
e = (1..5).each.each_slice(2)
p e.each { }.class
p (1..5).each.each_slice(2).each { }.class
r = (1..5).each_slice(2)
p r.each { }
p (1..5).each_slice(2).each { }
a = [1, 2, 3].each_slice(2)
p a.each { }
c = (1..4).each.each_cons(2)
p c.each { }.class
p (1..4).each.each_cons(2).each { }.class
e = [1, 2, 3, 4, 5].each.each_slice(2)
p e.each { }.class
t = 5.times.each_slice(2)
p t.each { }.class
h = { a: 1, b: 2 }.each.each_slice(1)
p h.each { }.class
c = (1..5).each.each_cons(2)
p c.each { }.class
p c.to_a
s = (1..5).each.each_slice(2)
p s.to_a, s.size, s.first
p s.map { |x| x.sum }
n = 0
s.each { |x| n += x.sum }
p n
