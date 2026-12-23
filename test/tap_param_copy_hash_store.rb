# A store into a local that holds a tap's parameter goes into the tap's
# receiver itself: a key or value of another kind widens the literal
p({ a: 1 }.tap { |t| u = t; u.merge!("k" => 2) })
h = { a: 1 }
h.tap { |t| w = t; w[3] = 4.5 }
p h
p([1].tap { |t| u = t; u << "s" })
a = [2]
a.tap { |t| v = t; v.push(:x) }
p a
