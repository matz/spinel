# A held each_with_index Enumerator's map given a held callable as its
# block: the callable takes the element and the index as they were
# yielded, as the chained form does.
e = [1, 2].each_with_index
pr = proc { |a| a }
p e.map(&pr)
p [1, 2].each_with_index.map(&pr)
p e.map(&proc { |a, b| [a, b] })
p e.map(&proc { |*r| r })

f = [[1, 2]].each_with_index
s = "first".to_sym
p f.map(&s)
p f.map(&:first.to_proc)
p f.map(&:first)

g = %w[a b c].each_with_index
t = "*".to_sym
p g.map(&t)
p g.select(&proc { |w, i| i > 0 })
