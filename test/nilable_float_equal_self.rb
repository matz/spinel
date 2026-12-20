# equal? on a Float local that is nil where it runs, and that a later
# `q ||= 1.5` makes a Float.
q = nil
p q.equal?(q)
r = 2.5
p q.equal?(r)
p r.equal?(q)
q ||= 1.5
p q
p q.equal?(q)
p q.equal?(r)
n = 0.0 / 0.0
p n.equal?(n)
