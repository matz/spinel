class Y
  def to_ary = [1, 2]
end if ARGV.empty?

class Z
  def to_ary = [3, 4]
end if ARGV.empty?

y = Y.new
a, b = y
p [a, b]
[y].each { |c, d| p [c, d] }
pr = proc { |e, f| [e, f] }
p pr.call(y)
p [[7, y]].map { |g, (h, i)| [g, h, i] }
p [y, Z.new].map { |j, k| [j, k] }
x = ARGV.empty? ? Z.new : y
m, n = x
p [m, n]

if ARGV.empty?
  class W
    def to_ary = [5, 6]
  end
end

w = W.new
q, r = w
p [q, r]
[w].each { |s, t| p [s, t] }

class V; end
class V; def to_ary = [1, 2]; end if ARGV.size > 5
o = V.new
a, b = o
p [a.class, b]
[o].each { |x, y| p [x.class, y] }
p proc { |x, y| [x.class, y] }.call(o)
p [o].map { |x, y| [x.class, y] }.first
begin
  o.to_ary
rescue NoMethodError => e
  p e.class
end

class T; end
class T; def to_ary = [7, 8]; end if ARGV.empty?
t = T.new
e, f = t
p [e, f]
[t].each { |x, y| p [x, y] }
