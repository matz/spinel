# A builtin's walk whose block changes the receiver answers as CRuby's:
# sort_by walks what the block pushes and sorts the values it yielded, and
# gsub raises "string modified" when the block changes the length.

a = [3, 1, 2]
p(a.sort_by { |x| a << 0 if a.size < 4; x })
b = %w[c a b]
p(b.sort_by { |x| b << "z" if b.size < 4; x })
f = [3.0, 1.0]
p(f.sort_by { |x| f << 0.5 if f.size < 3; x })
g = [3, 2]
p(g.sort_by { |x| g[0] = 100; x })
h = [3, 1, 2, 5]
p(h.sort_by { |x| h.pop; -x })
p [4, 2, 9].sort_by { |x| -x }

s = +"aaa"
p((s.gsub("a") { s << "b" if s.size < 5; "x" } rescue $!))
p s
w = +"abc"
p((w.gsub(/b/) { w.clear; "B" } rescue $!))
u = +"aXa"
p u.gsub(/a/) { u.size.to_s }
v = +"abc"
p v.sub(/b/) { v << "q"; "B" }
p v
n = 0
p "q1w2".gsub(/\d/) { n += 1; "N" }
p n

# reject keeps the element it yielded; select reads it again, as CRuby's
r = [1, 2, 3]
p(r.reject { |x| r.replace([5, 6]) if x == 1; x.even? })
q = [1, 2, 3]
p(q.select { |x| q[0] = 9; x.odd? })
c = [1, 2, 3]
p(c.reject { |x| c[0] = 7; false })
p [1, 2, 3, 4].reject(&:even?)
