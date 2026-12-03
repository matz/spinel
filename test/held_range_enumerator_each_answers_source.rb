# each with a block on an Enumerator a Range's blockless maker made, held in
# a local, answers what the maker's block form answers: the Range for
# each_with_index (over the Range or its each) and the walks after it, the
# memo for each_with_object, and a map's or a select's values through
# with_index. The Enumerators keep the Range as their source.
z = (1..3).each_with_index
p z.each { }
p z
w = (1..3).each.each_with_index
p w.each { }
o = (1..3).each_with_object([])
p o.each { |x, m| m << x }
o2 = (1..3).each.each_with_object([])
p o2.each { |x, m| m << x }
m = (1..3).map
p m.each { |x| x * 2 }
p m
mi = (1..3).map.with_index
p mi.each { |x, i| x * i }
mi1 = (1..3).map.with_index(1)
p mi1.each { |x, i| x * i }
si = (1..4).select.with_index
p si.each { |x, i| i.odd? }
ew = (1..3).each.with_index
p ew.each { }
ew1 = (1..3).each.with_index(1)
p ew1.each { }
ee = (1..3).each_entry
p ee.each { }
ei = (1..3).each_with_index.with_index
p ei.each { }
p (1..3).each_with_index.with_index { }
s = (1..3).each_with_index
p s.with_index { }
r = (1..3).each
p r.each_with_index { }
p (1..3).each_with_index.to_a
p (1..3).map.with_index { |x, i| x * i }

a = [1, 2, 3].each_with_index
p a.each { }
am = [1, 2, 3].map.with_index(1)
p am.each { |x, i| x * i }
ae = [1, 2, 3].each.each_with_index
p ae.each { }
n = 0
(1..3).each_with_index.each { |x, i| n += x * i }
p n
