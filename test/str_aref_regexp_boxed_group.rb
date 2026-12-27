# s[/re/, k] with k a value out of a mixed Hash: a String or a Symbol names
# a group, an Integer is its index, read once the pattern matched.
h = { k: "x", j: :x, i: 1, z: 0, n: "no" }
p "hello"[/(?<x>l+)/, h[:k]]
p "hello"[/(?<x>l+)/, h[:j]]
p "hello"[/(e)(l+)/, h[:i]]
p "hello"[/(e)(l+)/, h[:z]]
p "hello"[/(?<x>q+)/, h[:k]]
begin
  p "hello"[/(?<x>l+)/, h[:n]]
rescue IndexError => e
  p e.class
end
