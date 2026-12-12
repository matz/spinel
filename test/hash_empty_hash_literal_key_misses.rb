# An empty Hash literal looked up in a typed Hash is a key of another class:
# each lookup misses (or answers its default) as for any other such key.
h = {b: 2}
p h[{}]
p h.fetch({}, 0)
p h.key?({})
p h.include?({})
p h.delete({})
p h.dig({})
p h.values_at({}, :b)
begin
  h.fetch({})
rescue KeyError => e
  p e.message
end
g = {1 => 2}
p g[{}]
p g.fetch({}, 0)
p g.delete({})
p g.values_at({}, 1)
s = {"a" => 1}
p s[{}]
p s.key?({})
p s.dig({})
