# The value parameter of a Hash's pair iterators (map, select, reject and
# the rest) is a value of the Hash, as each's is: a String key stored into
# it widens the nested Hash literal.

h = {a: {b: 1}}
h.map { |k, v| v["z"] = 2 }
p h

g = {a: {b: 1}}
g.select { |k, v| v["y"] = 3; true }
p g

r = {a: {b: 1}}
r.reject { |k, v| v["x"] = 4; false }
p r

s = {a: {b: 1}}
s.sum { |k, v| v["s"] = 1; 0 }
p s

q = {a: {b: 1}}
q.group_by { |k, v| v["q"] = 1; 0 }
p q

m = {a: {b: 1}, c: {d: 2}}
m.flat_map { |k, v| v["f"] = 1; [k] }
m.filter_map { |k, v| v["g"] = 2; k }
m.find { |k, v| v["h"] = 3; false }
m.sort_by { |k, v| v["i"] = 4; k }
m.min_by { |k, v| v["j"] = 5; k.to_s }
m.group_by { |k, v| v["k"] = 6; 1 }
m.partition { |k, v| v["l"] = 7; true }
m.count { |k, v| v["m"] = 8; true }
m.any? { |k, v| v["n"] = 9; false }
p m

b = ARGV.size > 5 ? [1] : {x: {y: 1}}
b.map { |k, v| v["r"] = 2 }
p b

n = {a: {b: {c: 1}}}
n.map { |k, v| v.map { |k2, v2| v2["deep"] = 1 } }
p n

p({a: 1}.map { |k, v| v + 1 })
p({a: "s"}.select { |k, v| v.size > 0 })
