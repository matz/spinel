# The index an Enumerator's each_with_index or with_index hands a block is
# an Integer, beside a `<<` on it in a branch that never runs.
a = [1, 2]
f = a.map!
f.each_with_index { |x, i| case ARGV.size when 99 then i << :sym end; x + i }
p a
b = [10, 20]
g = b.map!
g.with_index(1) { |x, i| i << 2.5 if ARGV.size == 99; x * i }
p b
c = %w[p q]
h = c.each
h.with_index { |x, i| i << :z if ARGV.size == 99; p [x, i] }
