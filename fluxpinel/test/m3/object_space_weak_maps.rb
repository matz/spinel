# ObjectSpace::WeakMap and ObjectSpace::WeakKeyMap: the entries stay while
# the program holds the keys

m = ObjectSpace::WeakMap.new
k = "a"
m[k] = 1
p m[k], m.key?(k), m.include?(k), m.member?(k)
p m[k.dup], m.key?(k.dup)
p m.size, m.keys, m.values
k2 = Object.new
m[k2] = :v
p m.length
m.each_key { |x| p x.class }
p m.delete(k)
p m.delete(k) { |x| "none #{x}" }
p m.size

w = ObjectSpace::WeakKeyMap.new
w[k] = 2
p w[k], w["a"], w[k.dup], w.key?("a"), w.key?("b")
p w.getkey("a").equal?(k), w.getkey("b")
p w.delete("a"), w.delete("a"), w.delete("zz") { |x| x * 2 }
w[k] = 3
p w.clear.equal?(w), w[k]
begin
  w[1] = 2
rescue ArgumentError => e
  p e.message
end
p defined?(ObjectSpace::WeakMap), defined?(ObjectSpace::WeakKeyMap)

# a second, equal key replaces the first
wk = ObjectSpace::WeakKeyMap.new
a = +"k"
b = +"k"
wk[a] = 1
p wk.getkey(+"k").equal?(a)
wk[b] = 2
g = wk.getkey(+"k")
p [g.equal?(a), g.equal?(b)], wk[+"k"]

# each, each_pair, each_key and each_value need a block
wm = ObjectSpace::WeakMap.new
wm[a] = 1
%i[each each_pair each_key each_value].each do |m|
  begin
    wm.send(m)
  rescue LocalJumpError => e
    p [m, e.message]
  end
end
