# A key gathered by **opts stays there when a positional parameter of the
# same method, left out of the call, has the key's name.
def top(mode = nil, **opts)
  yield
  p([mode, opts])
end

def rest(mode = nil, *r, **opts)
  yield
  p([mode, r, opts])
end

class Store
  def open(mode = "r", **opts)
    yield
    p([mode, opts])
  end

  def scan(mode = nil, limit: 1, **opts)
    yield
    p([mode, limit, opts])
  end

  def twice(size = 3, copy = size * 2, **opts)
    yield
    p([size, copy, opts])
  end
end

top(mode: 1) { }
top(5, mode: 1) { }
top(other: 1) { }
rest(mode: 1) { }
rest(1, 2, mode: 3) { }

s = Store.new
s.open(mode: "w") { }
s.open("a", mode: "w") { }
s.scan(mode: 1) { }
s.scan(mode: 1, limit: 2) { }
s.twice(size: 9) { }
s.twice(4, copy: 9) { }

h = { mode: 7 }
top(**h) { }
s.open(**h) { }
s.scan(**h) { }
