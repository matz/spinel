# An alias inside the node its anchor names (`&1 [a, *1]`) is the node
# itself: an untagged Array or Hash is its anchor's from the start, so a
# list or a mapping can hold itself, as in Psych
require "yaml"
def show(y)
  v = YAML.unsafe_load(y)
  p v.inspect
rescue => e
  p [e.class, e.message]
end
l = YAML.unsafe_load("--- &1\n- a\n- *1\n")
p l[0], l[1].equal?(l), l.size
h = YAML.unsafe_load("--- &h\nname: x\nme: *h\n")
p h["name"], h["me"].equal?(h)
f = YAML.unsafe_load("--- &f [1, *f]\n")
p f[0], f[1].equal?(f)
m = YAML.unsafe_load("--- &m {k: *m, j: 2}\n")
p m["k"].equal?(m), m["j"]
n = YAML.unsafe_load("---\nouter:\n  inner: &i\n    - 1\n    - *i\n  again: *i\n")
p n["outer"]["inner"][1].equal?(n["outer"]["inner"]), n["outer"]["again"].equal?(n["outer"]["inner"])
k = YAML.unsafe_load("--- \n&k key: value\nother: *k\n")
p k
s = YAML.unsafe_load("--- \n- &s scalar\n- *s\n")
p s
show("--- &1\n- *2\n")
p YAML.load("--- &1\n- a\n- *1\n", aliases: true).then { |x| x[1].equal?(x) }

# a property inside a flow collection, and the !!seq and !!map tags, which
# leave the collection as it is
a = YAML.unsafe_load("--- &a [&b [*a, *b]]\n")
p a[0][0].equal?(a), a[0][1].equal?(a[0])
m = YAML.unsafe_load("--- {a: &x [*x]}\n")
p m["a"][0].equal?(m["a"])
["--- !!seq &a [1, *a]\n", "--- &a !!seq [1, *a]\n", "--- &a !!seq\n- 1\n- *a\n"].each do |y|
  v = YAML.unsafe_load(y)
  p [v[0], v[1].equal?(v)]
end
h = YAML.unsafe_load("--- &a !!map {k: *a}\n")
p h["k"].equal?(h)
h2 = YAML.unsafe_load("--- !!map &a\nk: *a\n")
p h2["k"].equal?(h2)
p YAML.unsafe_load("--- [&s x, *s, &t [*s]]\n")
p YAML.unsafe_load("--- [&q !!str x, *q]\n")
p YAML.unsafe_load("--- {a: &v 1, b: [*v]}\n")
