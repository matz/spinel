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

# The default value stays.
d = Hash.new(7)
d[:x] = 1
d.transform_values! { |v| v + 1 }
p d
p d[:nope]
