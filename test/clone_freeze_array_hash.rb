# clone(freeze: true/false/nil) on a poly Array, a typed Array and a Hash: true
# freezes the copy, false leaves it unfrozen, nil carries the receiver's flag.
u = [1, [2]]
p u.clone(freeze: true).frozen?
p u.clone(freeze: false).frozen?
p u.clone(freeze: nil).frozen?
p u.freeze.clone(freeze: nil).frozen?
p u.clone(freeze: false).frozen?
c = u.clone(freeze: true)
p c
p c.equal?(u)
a = [1, 2, 3]
p a.clone(freeze: true).frozen?
p a.freeze.clone(freeze: false).frozen?
s = ["x", "y"]
p s.clone(freeze: true).frozen?
h = {a: 1}
p h.clone(freeze: true).frozen?
p h.clone(freeze: false).frozen?
p h.clone(freeze: nil).frozen?
d = h.clone(freeze: false)
d[:b] = 2
p d
p h
h.freeze
p h.clone(freeze: nil).frozen?
p h.clone(freeze: false).frozen?
g = {"k" => [1, "v"]}
p g.clone(freeze: true).frozen?
f = h.clone(freeze: true)
begin
  f[:c] = 3
rescue FrozenError => e
  p e.class
end
fz = [true, false, nil]
fz.each do |v|
  p [1, [2]].clone(freeze: v).frozen?
  p({a: 1}.clone(freeze: v).frozen?)
  p [1.5].clone(freeze: v).frozen?
end
begin
  {a: 1}.clone(freeze: 1)
rescue ArgumentError => e
  p e.message
end
begin
  [1, "a"].clone(freeze: 1)
rescue ArgumentError => e
  p e.message
end
