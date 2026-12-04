# A method's block passed on to slice_when and chunk_while: the Enumerator
# calls the block when it is forced, after the method has returned, or the
# method consumes it at once (to_a, map, each, first). With a named and an
# anonymous block, a Proc, a String Array, and through a forwarder with a
# written name, a name out of a list, and a name read from a local.
def sw(o, &b) = o.slice_when(&b)
def cw(o, &b) = o.chunk_while(&b)
def an(o, &) = o.slice_when(&)
def ta(o, &b) = o.chunk_while(&b).to_a
def mp(o, &b) = o.chunk_while(&b).map(&:size)
def ea(o, &) = o.slice_when(&).each { |r| p r }
def fi(o, &b) = o.chunk_while(&b).first
def go(o, m, &b) = o.__send__(m, &b)
a = [1, 2, 4, 5, 7]
e = sw(a) { |x, y| y > x + 1 }
p e.to_a, e.to_a.size
p cw(a) { |x, y| y == x + 1 }.to_a
p an(a) { |x, y| y > x + 1 }.to_a
p ta(a) { |x, y| y == x + 1 }
p mp(a) { |x, y| y == x + 1 }
ea(a) { |x, y| y > x + 1 }
p fi(a) { |x, y| y == x + 1 }
pr = proc { |x, y| y > x + 1 }
p sw(a, &pr).to_a
p sw(%w[a b b c]) { |x, y| x != y }.to_a
p go(a, :slice_when) { |x, y| y > x + 1 }.to_a
[:slice_when, :chunk_while].each { |m| p go(a, m) { |x, y| y > x + 1 }.to_a }
m = [:chunk_while, :each][0]
p go(a, m) { |x, y| y.nil? || y == x + 1 }.to_a
