# Enumerable's sum, chunk_while and slice_when captured as a Method on an
# Array or a Hash, which takes them from Enumerable.
h = { a: 3, b: 1 }
m = h.method(:sum)
p m.owner, m.arity
p m.call { |k, v| v }
p m.call([]) { |k, v| [v] }
p h.method(:chunk_while).call { |x, y| x[1] > y[1] }.to_a
p h.method(:slice_when).call { |x, y| true }.to_a
a = [1, 2, 4, 5, 7]
p a.method(:chunk_while).call { |x, y| y == x + 1 }.to_a
p a.method(:slice_when).call { |x, y| y != x + 1 }.to_a
p a.method(:chunk_while).owner, a.method(:slice_when).arity
# Enumerable's methods are C in CRuby: their parameters follow the arity
p h.method(:sum).parameters, h.method(:chunk_while).parameters, a.method(:slice_when).parameters
p h.method(:sort_by).parameters, h.method(:inject).parameters, a.method(:group_by).parameters, h.method(:each_slice).parameters
p h.method(:sum).inspect
