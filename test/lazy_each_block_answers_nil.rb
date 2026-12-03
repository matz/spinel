# `each { }` on a lazy chain with a stage runs the block on each item the
# stages pass, as they pass it, and answers nil (a `break` answers its
# value). A bare `lazy`'s each answers the source's.

a = [1, 2, 3]
p a.lazy.each { |v| v }
p a.lazy.with_index.each { |v, i| print v + i, " " }
p a.lazy.with_index(1).each { |v, i| print v * i, " " }
p a.lazy.each_with_index.each { |v, i| }
p a.lazy.uniq.each { |v| }
p a.lazy.compact.each { |v| }
x = a.lazy.with_index.each { |v, i| break v * 10 if i == 1 }
p x
p a.lazy.with_index.each { |v, i| break v if i == 9 }

p a.lazy.map { |v| print "m", v, " "; v * 2 }.each { |v| print "e", v, " " }
p a.lazy.select(&:odd?).each { |v| print v, " " }
p a.lazy.reject(&:odd?).map { |v| v + 1 }.each { |v| print v, " " }
p a.lazy.filter_map { |v| v * 3 if v > 1 }.each { |v| print v, " " }
p a.lazy.flat_map { |v| [v, -v] }.each { |v| print v, " " }
p a.lazy.take(2).each { |v| print v, " " }
p a.lazy.drop_while { |v| v < 2 }.each { |v| print v, " " }
p a.lazy.take_while { |v| v < 3 }.each { |v| print v, " " }
p a.lazy.map { |v| [v, v * v] }.each { |v, sq| print v + sq, " " }
p a.lazy.with_index.map { |v, i| v * i }.each { |v| print v, " " }

l = a.lazy.map { |v| v + 100 }
r = l.each { |v| print v, " " }
p r

p (1..).lazy.map { |v| v * 2 }.each { |v| break v if v > 5 }
p (1..).lazy.select(&:even?).each { |v| next if v == 2; print v, " "; break if v > 7 }
e = Enumerator.new { |y| y << 1; y << 2; y << 3 }
p e.lazy.map { |v| v * 5 }.each { |v| print v, " " }
p %w[x y].lazy.map(&:upcase).each { |s| print s, " " }

def first_odd_scaled(xs) = xs.lazy.select(&:odd?).each { |v| return v * 100 }
p first_odd_scaled([2, 4, 7, 9])
p first_odd_scaled([2])

# a with_index pair reaches each's block packed in one value
b = %w[w v]
p b.lazy.with_index.each { |x| p x }
p b.lazy.with_index.each { |x, i| p [i, x] }
p (1..).lazy.with_index.each { |x| break x if x[1] > 1 }
