# Array#fetch(i, &b) where b is the forward of a block the caller did not
# give: an index outside the Array raises IndexError, as with no block,
# where the absent block's nil was answered.

def f(a, x, &b) = a.fetch(x, &b)
begin
  p f([1, 2], 5)
rescue IndexError => e
  p e.message
end
p f([1, 2], 5) { |i| i * 3 }
p f([1, 2], -1)

def fs(a, x, &b) = a.fetch(x, &b)
begin
  p fs(["a", "b"], -3)
rescue IndexError => e
  p e.message
end
p fs(["a", "b"], 9) { |i| "d#{i}" }

def k(t, *a, &b) = t.fetch(*a, &b)
begin
  p k([1, 2], 5)
rescue IndexError => e
  p e.message
end
p k([1, 2], 5) { |i| i * 2 }
p k([1, 2], 5, 7)

def g(h, x, &b) = h.fetch(x, &b)
begin
  p g({a: 1}, :z)
rescue KeyError => e
  p e.message
end
p g({a: 1}, :z) { |x| x.to_s }
