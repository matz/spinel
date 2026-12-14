# Hash#transform_keys! / transform_values! on a direct literal (KieranP #2355)
p({ a: 1, b: 2 }.transform_keys!(&:to_s))       # key type sym -> str
p({ a: 1, b: 2 }.transform_keys! { |k| k.to_s })
p({ a: 1, b: 2 }.transform_values!(&:to_s))
p({ a: 1, b: 2 }.transform_keys! { |k| k })
h = { a: 1, b: 2 }
h.transform_values! { |v| v * 10 }               # variable form (same variant)
p h

# a block that breaks: the answer is the break's value, and the entries
# walked before it stay changed, as the bang forms change them in place
g = { a: 1, b: 2, c: 3 }
p(g.transform_values! { |v| break v * 100 if v == 2; v + 10 })
p g
k = { 3 => :a, 5 => :b, 4 => :c, 9 => :d }
p(k.transform_keys! { |x| break :stop if x == 9; x - 1 })
p k
# ... a next's value is the block's, and a walk the break never leaves
# answers the receiver
n = { a: 1, b: 2 }
p(n.transform_values! { |v| next v * 7 if v == 1; break 0 if v > 5; v }.equal?(n))
p n
m = { 1 => :a, 2 => :b }
p(m.transform_keys! { |x| next x * 10 if x == 1; break 0 if x > 5; x }.equal?(m))
p m
# ... and through &. a nil receiver answers nil
z = [nil, { 1 => 1, 2 => 2 }]
z.each { |e| p(e&.transform_keys! { |x| break :stop if x == 2; x * 10 }, e) }
# (only nil: false&. still calls the method)
begin
  f = [false, { 1 => 1 }].first
  f&.transform_keys! { |x| break :stop if x == 2; x * 10 }
rescue NoMethodError => e
  p e.class
end
