# merge! and update with a splatted list on a Hash held boxed.
h = {a: 1}
hs = [{b: 2}, {c: 3}]
r = [h, :x][0].merge!(*hs)
p h, r.equal?(h)
g = {"k" => 1}
[g, 1][0].update(*[{"j" => 2}])
p g
e = {z: 0}
[e, nil][0].merge!(*[])
p e
f = {a: 1}.freeze
begin
  [f, 1][0].merge!(*hs)
rescue => ex
  p ex.class
end
