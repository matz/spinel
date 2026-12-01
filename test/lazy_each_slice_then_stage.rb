# A lazy chain over a finite source with a stage after each_slice or each_cons
# answers as CRuby's: its eager form agrees.
h = {k: 1, j: 2, m: 3}
p h.values.lazy.each_slice(2).map { |x| x.sum }.first
p h.values.lazy.each_slice(1).map { |(x)| x }.to_a
a = [1, 2]
a << 3
p a.lazy.each_cons(2).map { |x, y| x + y }.to_a
p a.lazy.each_slice(2).select { |s| s.size == 2 }.first(1)
p a.lazy.each_slice(2).first
p a.lazy.map { |x| x * 10 }.each_slice(2).to_a
