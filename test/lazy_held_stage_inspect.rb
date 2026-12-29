# What a held Lazy prints, and a second run of one with a state of its own.
def id(l) = l
l = id([1, 2, 3].lazy)
p l.zip([1, 2]), l.zip([1], [2]), l.zip
p l.each_with_index, l.with_index, l.with_index(2), l.with_index(nil), l.with_index { }
p l.each_with_object([]), l.each_with_object(nil), l.with_object("s"), l.drop(1), l.take(2), l.take(0)
p l.uniq, l.compact, l.collect_concat { }, l.each_slice(2)
z = l.zip([4, 5])
p z.to_a, z.to_a, z.size, l.zip.to_a
i = l.with_index
p i.to_a, i.to_a, i.first
u = l.uniq { |x| x % 2 }
p u.to_a, u.to_a, l.with_index("a".size).to_a
p l.each_with_index { }.class, l.map { |x| x }.each_with_index { }.class
