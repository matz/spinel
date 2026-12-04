# String#upto with a boxed end or exclusive flag, with and without a block,
# as the arms of a rest's splat and directly.

def k(t, *a, &b) = t.upto(*a, &b)
k("a", "c") { |s| puts s }
p k("a", "c", true).to_a
k("a", "c", true) { |s| puts s }
p(k("x", "z") { |s| s })

def m(t, *a)
  t.upto(*a) { |s| print s, " " }
end
p m("x", "z")

x = ["c", true, 3]
p "a".upto(x[0], x[1]).to_a
p "a".upto(x[0]).to_a
"a".upto(x[0], x[1]) { |s| puts s }
begin
  "a".upto(x[2]) { |s| puts s }
rescue TypeError => e
  p e.message
end
