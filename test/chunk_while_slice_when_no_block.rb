# chunk_while and slice_when make their block a Proc first: called with
# no block they raise CRuby's ArgumentError on an Array, a Hash, a Range,
# an Enumerator and a boxed collection, and a boxed value that is no
# collection raises NoMethodError.
def try
  p yield
rescue ArgumentError, NoMethodError => e
  p [e.class, e.message]
end

a = [1, 2, 4]
try { a.chunk_while }
try { a.slice_when }
h = {a: 1}
try { h.chunk_while }
try { h.slice_when }
r = (1..3)
try { r.chunk_while }
try { r.slice_when }
s = ("a".."c")
try { s.slice_when }
e = [1, 2].each
try { e.chunk_while }
try { e.slice_when }
x = [[1], 2][ARGV.size]
try { x.chunk_while }
try { x.slice_when }
y = [3, [1]][ARGV.size]
try { y.chunk_while }
p a.chunk_while { |i, j| j == i + 1 }.to_a
p a.slice_when { |i, j| j != i + 1 }.to_a
