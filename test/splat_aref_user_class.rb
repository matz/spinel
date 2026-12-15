class Grid
  def [](a, b = 0, **kw) = [:grid, a, b, kw]
end

class Tbl
  def [](k) = [:tbl, k]
end

def pick(o, *args) = o[*args]

mixed = [Grid.new, [10, 20, 30, 40], "abcdef", Tbl.new]
mixed.each do |o|
  p o.class
  if o.is_a?(Tbl)
    p pick(o, 5)
  else
    p pick(o, 1, 2)
    p pick(o, 1)
  end
end

g = Grid.new
args = [1, 2]
p g[*args]
p g[*[3]]
t = Tbl.new
p t[*[7]]

[[], [1, 2, 3, 4]].each do |a|
  pick(g, *a)
rescue ArgumentError => e
  puts e.message
end
o = [Grid.new, [10, 20, 30]].first
[[], [1, 2, 3, 4]].each do |a|
  pick(o, *a)
rescue ArgumentError => e
  puts e.message
end
