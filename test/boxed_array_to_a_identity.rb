# to_a, to_ary and deconstruct on an Array held in a boxed slot answer the
# Array itself, so equal? holds and a push through the answer reaches it.
a = [1]
a = nil if ARGV.size > 99
p a.to_a.equal?(a)
p a.to_ary.equal?(a)
p a.deconstruct.equal?(a)
p a.itself.equal?(a)
b = a.to_a
p b.equal?(a)
b << 2
p a
p a.equal?(a.to_a)
S = Struct.new(:x, :y)
s = S.new(1, 2)
s = 5 if ARGV.size > 99
p s.deconstruct.equal?(s), s.deconstruct
h = {k: 1}
h = nil if ARGV.size > 99
p h.to_a.equal?(h), h.to_a
