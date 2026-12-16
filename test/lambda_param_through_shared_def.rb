UP = ->(s) { puts s.upcase }

def inner = UP
def left = inner
def right = inner
def either = rand < 2 ? left : right
def outer = either

outer.call("shared")
either.call("again")
inner.call("direct")
