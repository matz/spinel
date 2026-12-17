class Range; def each; yield 9; end; end
r = 1..3
p r.each_entry(&(r = 4..6; proc { |x| nil }))
p r
