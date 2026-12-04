# A rest's splat into String#bytesplice, which counts its arguments in its
# body (2, 3 or 5), is split by the rest's size as the builtins with a
# fixed count are: each arm takes the boxed arguments of mixed calls.

def k(t, *a, &b) = t.bytesplice(*a, &b)
p k(+"hello", 1, 2, "XY")
p k(+"hello", 1..2, "XY")
p k(+"hello", 0, 1, "XYZ", 1, 2)
p k(+"hello", 0..1, "XYZ", 1..2)
begin
  k(+"hello", 1)
rescue ArgumentError => e
  p e.message
end
begin
  k(+"hello", 1, 2, 3, 4, 5, 6)
rescue ArgumentError => e
  p e.message
end

def m(t, *a) = t.match(*a)
p m("abcabc", /b/, 2).begin(0)
p m("abcabc", /c/)[0]
begin
  m("abc", /a/, 1, 2)
rescue ArgumentError => e
  p e.message
end
