# A Regexp compiled at run time again from the same source and options
# matches as the first one does; other options make another pattern, and a
# pattern that fails to compile raises RegexpError each time
%w[alpha beta alpha beta].each { |w| p "x alpha beta" =~ /\b#{w}\b/ }
3.times { p((Regexp.new("(a" + "b" * 3) rescue [$!.class, $!.message])) }
p Regexp.new("ab").match?("xab")
a = Regexp.new("a.c")
b = Regexp.new("a.c", Regexp::IGNORECASE)
c = Regexp.new("a.c", Regexp::MULTILINE)
d = Regexp.new("a.c")
p a.match?("ABC"), b.match?("ABC"), c.match?("a\nc"), a.match?("a\nc"), d.match?("abc")
p a.source, b.inspect, c.options, d.options
2.times do
  r = Regexp.new("(?<y>\\d+)-(?<m>\\d+)")
  md = r.match("2026-12")
  p r.names, md[:y], md[:m]
end
p Regexp.union("a", "b").match?("b"), Regexp.union("a", "b") == Regexp.union("a", "b")
2.times { p Regexp.new("é").match?("café") }
# each compile is a Regexp of its own: two from one source are == and are
# two objects, and both match
x = Regexp.new("a")
y = Regexp.new("a")
p x.equal?(y), x == y, x.eql?(y), x.object_id == y.object_id, x.equal?(x)
p x.match?("cat"), y.match?("cat"), x =~ "cat", y =~ "cat"
s = "b+"
m = /#{s}/
n = /#{s}/
p m.equal?(n), m == n, m.object_id == n.object_id
p m.match("abbc")[0], n.match("abbc")[0]
h = {}.compare_by_identity
h[x] = 1
h[y] = 2
p h.size, h[x], h[y]
rs = %w[k k k].map { |w| /#{w}/ }
p rs.map { |r| r.source }, rs.uniq.size, rs.uniq { |r| r.object_id }.size
