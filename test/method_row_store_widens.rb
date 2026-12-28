# A Method of a storing builtin taken on a row of a nested Array and held,
# passed on or yielded: the row takes an element of another kind, and the
# nested Array shows it.
rows = [[1, 2], [3]]
rows.each { |r| m = r.method(:map!); m.call { |x| x + 1 } }
p rows, rows.sum { |r| r.sum }
ss = [["a"], ["b", "c"]]
ss.each { |r| [1, nil].each(&r.method(:unshift)) }
p ss
def add(row, v) = row.method(:insert).call(0, v)
t = [[1], [2]]
t.each { |r| add(r, :z) }
p t
class Grid
  attr_reader :rows
  def initialize; @rows = [[1, 2], [3]]; end
  def each_filler; @rows.each { |r| yield r.method(:fill) }; end
end
g = Grid.new
g.each_filler { |f| f.call("x") }
p g.rows
rows.each_with_index { |r, i| m = r.method(:replace); m.call([i, "r"]) }
p rows
n = [[1, 2], [3, 4]]
n.each { |r| [5].each(&r.method(:<<)) }
p n.map(&:sum)
def run(m, *v) = m.call(*v)
a = [[1, 2], [3]]
a.each { |r| m = r.method(:map!); m.call { |x| x * 1.5 } }
p a
b = [[1, 2], [3]]
b.each { |r| m = r.method(:concat); m.call(["s"]) }
p b
c = [[1, 2], [3]]
c.each { |r| run(r.method(:fill), "z") }
p c
d = [[1.5], [2.5]]
d.each { |r| m = r.method(:insert); m.call(0, 7) }
p d
e = [[1, 2], [3]]
f = e.first
m = f.method(:unshift)
m.call(:a)
p e, f
h = {a: [1, 2], b: [3]}
h.each_value { |v| k = v.method(:map!); k.call { |x| "#{x}!" } }
p h
