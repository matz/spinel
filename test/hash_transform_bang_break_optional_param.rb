# A break in a transform_values! or transform_keys! block with an optional
# parameter or a block-local keeps the entries walked before it.
# binding shapes, each with a break part way
def t(h, r) = p([h, r])
h = {a: [1, 2], b: [3], c: 9}
t(h, h.transform_values! { |a, b = 6| break :x if a == 9; [a, b] })
h = {a: [1, 2], b: [3, 4, 5, 6], c: 9}
t(h, h.transform_values! { |a, b = 6, *r, c| break :x if a == 9; [a, b, r, c] })
h = {a: [1, 2], b: [3], c: 9}
t(h, h.transform_values! { |a, b = 6, c| break :x if a == 9; [a, b, c] })
h = {a: [1, 2], b: [], c: 9}
t(h, h.transform_values! { |a = 7, b = a| break :x if a == 9; [a, b] })
h = {a: [1, 2], b: nil, c: 9}
t(h, h.transform_values! { |a = 7| break :x if a == 9; [a] })
h = {a: [1, 2], b: nil, c: 9}
t(h, h.transform_values! { |a = 7, *r| break :x if a == 9; [a, r] })
h = {a: [1, 2], b: nil, c: 9}
t(h, h.transform_values! { |a, b = 1, *| break :x if a == 9; [a, b] })
# a default that leaves, or goes on to the next
h = {a: [1, 2], b: 3, c: 4}
h = {a: [1], b: 3, c: 4}
t(h, h.transform_values! { |a, b = (break a if a == 3; 5)| [a, b] })
# outer names, block-locals
v = 100; k = 200; u = 300
h = {a: 1, b: 2, c: 3}
t(h, h.transform_values! { |v, k = 1; u| u = v + k; next 0 if v == 1; break u if v == 3; u })
p v, k, u
h = {a: 1, b: 2}
t(h, h.transform_values! { |v; u| break u if v == 2; u = v * 5 })
h = {a: 1, b: 2}
begin
  h.transform_values! { |v, k = 1| raise "no" if v == 2; v + k }
rescue => e
  p e.message, h
end
def leave(h) = h.transform_keys! { |k, z = 1| return z if k == :b; k.to_s }
h = {a: 1, b: 2}
t(h, leave(h))
n = nil
p(n&.transform_values! { |v, k = 1| break v })
begin
  {a: 1}.freeze.then { |f| f.transform_values! { |v, k = 1| break v } }
rescue => e
  p e.class
end

# the same on a boxed receiver
def pick(i) = [{a: 1, b: 2}, [1], "s"][i]
x = pick(0)
p(x.transform_keys! { |v, k = 1| break :e if v == :b; :c })
p x
x = pick(0)
p(x.transform_values! { |v, k = 1| break "e" if v == 2; v + k })
p x
x = pick(0)
p(x.transform_values! { |v| break 3 if v == 2; v + 1 })
p x
x = pick(0)
p(x.transform_keys! { |v| break 4 if v == :b; :c })
p x

# transform_keys! on a Hash the program knows
h = {a: 1, b: 2}
p(h.transform_keys! { |k, z = 1| break :e if k == :b; :c })
p h

# in a reopened Hash, and on a boxed receiver beside a class with a
# transform_values! of its own
class Hash
  def bump! = transform_values! { |a, b = 6, *r| break r if a == 2; a + b }
end
h = {a: 1, b: 2}
p h.bump!, h
class Box
  def transform_values! = :mine
end
[{a: 1, b: 2}].each { |x| p(x.transform_values! { |a, b = 6| break b if a == 2; a + b }); p x }
p [Box.new, 1].first.transform_values!
