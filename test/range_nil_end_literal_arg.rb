# A literal Range's end written as nil is nil, passed to a method too: the
# parameter holds it, beside an Integer from another call.
def show(x) = p(x)
show((0..nil).end)
show(5)
show((0..).end)
show((1..4).end)
def both(a, b) = [a, b]
p both((0..nil).end, (1..2).end)
