# to_a of a value that may be a Hash or an Array runs the to_a the program
# gives the class.
class Hash; def to_a = [:hash, size]; end
def list(v) = v.to_a
h = [{ a: 1 }, nil][0]
p h.to_a, list(h), list([1, 2]), list(nil), list(1..3)
p({ a: 1 }.to_a, h.send(:to_a), h.map { |k, v| [k, v] })

class Array; def to_a = [:array, size]; end
a = [[1, 2], nil][0]
p a.to_a, list(a), list(h), list(1..2)
