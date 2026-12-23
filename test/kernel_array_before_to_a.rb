# Array(o) ahead of the definition of o's to_a or to_ary wraps o.
class O; end
o = O.new
a = Array(o)
p a.size, a[0].class
Array(o).each { |e| p e.class }
class O; def to_a = [7, 8]; end
p Array(o)

class Q; end
q = Q.new
p Array(q).size
module Listed; def to_ary = [1, 2]; end
Q.include(Listed)
p Array(q)
