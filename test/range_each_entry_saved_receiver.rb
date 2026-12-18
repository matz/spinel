class Range; def each; yield 9; end; end
r = 1..3
p r.each_entry(&(r = 4..6; proc { |x| nil }))
p r

# A literal argument does not need staging, but the result still does.
r = 1..3
p r.each_slice(1) { r = 4..6 }
p r
r = 1..3
p r.each_cons(1) { r = 4..6 }
p r
