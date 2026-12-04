# A method whose literal block to a forwarder `o.__send__(m, &b)` has a
# `yield`: the yield calls the method's own block, for an Array and a Hash
# receiver alike.
def go(o, m, &b) = o.__send__(m, &b)
def wrap(o, m) = go(o, m) { |x, y| yield x, y }
def wrap1(o, m) = go(o, m) { |x| yield x }
def wrapk(o, m, k) = go(o, m) { |x| yield x + k }
def deep(o, m) = wrap1(o, m) { |x| yield x * 2 }
p wrap([1, 2, 4], :slice_when) { |x, y| y - x > 1 }.to_a
p wrap([1, 2, 4], :chunk_while) { |x, y| y - x <= 1 }.to_a
p wrap1([1, 2, 3], :map) { |x| x + 1 }
p wrap1([1, 2, 3], :select) { |x| x.odd? }
p wrapk([1, 2, 3], :map, 10) { |x| x * 2 }
p deep([1, 2, 3], :map) { |x| x + 1 }
p wrap({ a: 1, b: 2 }, :select) { |k, v| v > 1 }
