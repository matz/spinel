# transform_values! and transform_keys! change the receiver entry by entry.

# A break leaves the entries before it changed and answers its value.
g = {a: 1, b: 2, c: 3}
p(g.transform_values! { |v| break v * 100 if v == 2; v + 10 })
p g
k = {3 => :a, 5 => :b, 4 => :c, 9 => :d}
p(k.transform_keys! { |x| break :stop if x == 9; x - 1 })
p k

# A new key that is an old key of a later entry keeps the place of the old key.
h = {3 => :a, 5 => :b, 4 => :c, 9 => :d}
p h.transform_keys! { |x| x - 1 }
p h
s = {1 => :a, 2 => :b}
p s.transform_keys! { |x| 3 - x }
p s
c = {a: 1, b: 2, c: 3}
p c.transform_keys! { |x| x == :a ? :b : x }
p c

# The answer is the receiver.
a = {a: 1, b: 2}
p a.transform_keys!(&:to_s).equal?(a)
p a
p a.transform_values! { |v| v * 2 }.equal?(a)
p a
e = {}
p e.transform_values! { 1 }
p e.transform_keys! { 1 }

# A frozen receiver raises before the block runs.
f = {a: 1}.freeze
begin
  f.transform_values! { |v| p v }
rescue => x
  p x.class
end
begin
  f.transform_keys! { |v| p v }
rescue => x
  p x.class
end

# A block that freezes the receiver: the write after it raises.
z = {a: 1}
begin
  z.transform_values! { z.freeze; 2 }
rescue => x
  p x.class
end
p z
y = {a: 1, b: 2}
begin
  y.transform_keys! { |n| y.freeze; n.to_s }
rescue => x
  p x.class
end
p y

# A block that deletes a key: each entry goes to the block one time, and
# an entry that is gone does not.
w = {a: 1, b: 2, c: 3}
seen = []
r = w.transform_values! { |v| seen << v; w.delete(:a) if v == 1; v * 10 }
p seen, r.sort
w = {a: 1, b: 2, c: 3}
p w.transform_values! { |v| w.delete(:c) if v == 1; v * 10 }
w = {a: 1, b: 2, c: 3}
seen = []
w.transform_keys! { |n| seen << n; w.delete(:b) if n == :a; n.to_s }
p seen, w

# A block that changes the content of a key: the entry stays an entry.
mk = [2]
w = {a: 1, mk => 2, c: 3}
seen = []
w.transform_values! do |v|
  seen << v
  mk << 9 if v == 1
  mk.pop if v == 3
  v * 10
end
p seen, w.values
mk = [2]
w = {a: 1, mk => 2, c: 3}
w.transform_values! { |v| mk << 9 if v == 1; v * 10 }
p w.values, w

# A Hash that compares by identity keeps two keys with the same content.
i = {}.compare_by_identity
ka = +"x"
kb = +"x"
i[ka] = 1
i[kb] = 2
n = 0
p i.transform_keys! { |_| n += 1; :z }, n, i.compare_by_identity?
i = {}.compare_by_identity
i[+"x"] = 1
i[+"x"] = 2
n = 0
p i.transform_keys! { |s| n += 1; s + n.to_s }, n

# The default value stays.
d = Hash.new(7)
d[:x] = 1
d.transform_values! { |v| v + 1 }
p d
p d[:nope]
