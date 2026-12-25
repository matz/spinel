# A tap's parameter written back from a copy, then stored into with a key
# of another kind: the receiver the tap was given widens to take it
p({ a: 1 }.tap { |t| u = t; t = u; t.merge!("k" => 2) })
h = { a: 1 }
r = h.tap { |t| v = t; t = v; t["s"] = 3 }
p h, r
p({ a: 1 }.tap { |t| t.merge!("k" => 2) })
