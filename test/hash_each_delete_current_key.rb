# Deleting the key just yielded inside Hash#each, each_pair, each_key or
# each_value yields every entry, for String, Symbol, Integer and mixed keys.
h = {"a" => 1, "b" => 2, "c" => 3}
h.each { |k, v| h.delete(k) }
p h
s = {a: 1, b: 2, c: 3, d: 4}
s.each_key { |k| s.delete(k) }
p s
i = {1 => "a", 2 => "b", 3 => "c"}
i.each { |k, v| i.delete(k) }
p i
m = {1 => :x, "two" => 2, three: 3.0}
seen = []
m.each_pair { |k, v| seen << k; m.delete(k) }
p seen, m
v = {"x" => 1, "y" => 2, "z" => 3}
vals = []
v.each_value { |x| vals << x; v.delete(v.key(x)) }
p vals, v
w = {"p" => 1, "q" => 2, "r" => 3}
got = []
w.each { |k, _| got << k; w.delete(k) if k == "q" }
p got, w
n = {a: 1, b: 2}
r = []
n.each { |k, x| r << k; next if k == :a }
p r
