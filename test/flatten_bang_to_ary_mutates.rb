# flatten! answers nil and writes nothing back where a to_ary answered nil, whatever it did to the Array.
class M
  def initialize(&b) = @b = b
  def to_ary = @b.call
end
a = ["before"]
a << M.new { a[0] = "after"; nil }
p a.flatten!.nil?, a[0], a.size
b = []
b << M.new { b.replace([2]); [1] }
p b.flatten!, b
c = [0]
c << M.new { [[1], [2]].flatten; nil }
p c.flatten!.nil?, c.size, c.flatten!(1).nil?
d = [0]
d << M.new { raise IOError, "no" }
begin
  d.flatten!
rescue IOError => e
  p e.message, d.size
end
p [1, 2].flatten!, [1, [2]].flatten!, [1, [[2]]].flatten!(1), [1, []].flatten!
e = []
e << M.new { e.clear; nil }
e << [2]
p e.flatten!.nil?, e.empty?
g = [M.new { nil }, [2, [3]]]
p g.flatten!.size, g[1..]
h = [M.new { [4] }]
h << h
begin
  h.flatten!
rescue ArgumentError => x
  puts x.message
end
