# A held name's send of max_by, min_by and tally shares one copy among the
# calls that take it, one at a time: a send that leaves the optional
# argument out does not decide the arm for a later one that passes it.
def nm = :max_by
def nn = :min_by
def nt = :tally
a = [1, 2, 3]
p :max_by.to_proc.call(a) { |x| -x }
p a.public_send(nm, 2) { |x| -x }
p :min_by.to_proc.call(a) { |x| -x }
p a.public_send(nn, 2) { |x| -x }
h = {}
p :tally.to_proc.call(a)
a.public_send(nt, h)
p h
