# A String key stored through the value of a Hash's pair in each_with_object
# (destructured, or read as pair[1]) and reverse_each, and through the pair
# of an Array of pairs that a parameter takes beside a Hash, widens the
# nested Hash literal.

w = {a: {b: 1}}
w.each_with_object([]) { |(k, v), acc| v["z"] = 2 }
p w

u = {a: {b: 1}}
u.each_with_object([]) { |kv, acc| kv[1]["y"] = 3 }
p u

r = {a: {b: 1}, c: {d: 2}}
r.reverse_each { |k, v| v["x"] = 4 }
p r

s = {a: {b: 1}}
s.reverse_each { |k, v| v["q"] = 5 }
p s

def f(x) = x.map { |k, v| v["m"] = 1; k }
p f({a: {b: 1}}), f([[:a, {b: 2}]])

def g(x) = x.each { |k, v| v["n"] = 1 }
p g({a: {b: 1}}), g([[:a, {b: 2}]])
