# A method filling a caller's Array through a block, where the elements are
# Arrays and no caller reads the method's value.
def go(n) = yield([n])

def push(r) = go(1) { |a| r << a }
def outer(r) = inner(r)
def inner(r) = go(2) { |a| r.push(a) }

r = []
push(r)
outer(r)
p r
