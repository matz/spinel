# Hash#compact! and Hash#fetch_values
h = {"a" => nil, "b" => 1, "c" => nil, "d" => false}
p h.compact!
p h
p h.compact!
p({}.compact!)

d = Hash.new(5)
d["x"] = nil
d["y"] = 2
d.compact!
p d, d["zz"]

f = {"a" => nil}.freeze
begin
  f.compact!
rescue FrozenError => e
  p e.class
end
begin
  {"a" => 1}.freeze.compact!
rescue FrozenError => e
  p e.class
end

g = {"a" => 1, :b => 2, 3 => nil}
p g.fetch_values("a", :b, 3)
p g.fetch_values
p g.fetch_values("a", "a")
begin
  g.fetch_values("a", "zz")
rescue KeyError => e
  p e.class, e.message, e.key, e.receiver.equal?(g)
end
p g.fetch_values("a", "q", :w) { |k| k.to_s * 2 }
p({"a" => 1}.fetch_values("a"))

require "json"
t = JSON.parse('{"a":null,"b":1,"c":null}')
p t.compact!
p t
p t.compact!
begin
  {a: 1}.compact!(1)
rescue ArgumentError => e
  p e.message
end
begin
  JSON.parse('{"a":1}').freeze.compact!
rescue FrozenError => e
  p e.class
end

# the block of fetch_values changes the receiver: later keys read the update
u = JSON.parse('{"a":1}')
p u.fetch_values("missing", "a") { u["a"] = 2; 9 }
v = {"a" => 1}
p v.fetch_values("missing", "a") { v["a"] = 2; 9 }

# a Hash of many nil values compacts in one pass, and keeps the order
big = {}
200_000.times { |i| big[i] = nil }
big[:keep1] = 1
big[200_001] = nil
big[:keep2] = 2
p big.compact!.size, big.keys
big2 = Hash.new(7)
50_000.times { |i| big2[i] = i.odd? ? i : nil }
big2.compact!
p big2.size, big2.first, big2.keys.last, big2[:none]
jb = JSON.parse("{" + (0...50_000).map { |i| "\"k#{i}\":#{i % 3 == 0 ? i : 'null'}" }.join(",") + "}")
jb.compact!
p jb.size, jb.keys.first(3), jb.keys.last
