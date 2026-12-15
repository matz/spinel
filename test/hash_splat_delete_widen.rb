# A nested Hash reached through a `**` entry of the Hash it is deleted or
# fetched from widens for a String key stored into it; an entry under
# another key stays as it is.

def put(x) = x["z"] = 2

inner = {b: 1}
outer = {**{a: inner}}
put(outer.delete(:a))
p inner

i1 = {b: 1}
i2 = {c: 2}
o = {**{a: i1}, k: i2}
put(o.delete(:a))
p i1, i2

i3 = {d: 3}
base = {a: i3}
o2 = {**base}
put(o2.delete(:a))
p i3

o3 = {x: 1, **{y: {e: 4}}}
put(o3.fetch(:y))
p o3
