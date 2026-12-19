# A Proc, a lambda or a Method handed as the block of a Hash's in-place
# filter (select!, filter!, reject!, keep_if, delete_if) takes the key and
# the value as two values, as a literal block does, on any receiver.

pr = proc { |k, v| v > 1 }
p({ a: 9 }.select!(&pr))
p({ a: 0 }.reject!(&pr))
p({ a: 0, b: 2 }.keep_if(&pr))
p({ a: 0, b: 2 }.delete_if(&pr))
p({ a: 0, b: 2 }.filter!(&pr))

def mk = { a: 0, b: 5 }
p mk.select!(&pr)
p mk.reject!(&pr)

h = { "x" => 5, "y" => 0 }
q = ->(k, v) { v.zero? }
p h.select!(&q)
p h

first = proc { |k| k == :b }
g = { a: 1, b: 2 }
p g.reject!(&first)
p g

def big?(k, v) = v > 10
m = method(:big?)
w = { p: 5, q: 50 }
p w.keep_if(&m)

one = ->(pair) { true }
begin
  { a: 1 }.select!(&one)
rescue ArgumentError => e
  p e.class
end

rest = proc { |*a| a.size == 2 }
p({ a: 1 }.select!(&rest))
