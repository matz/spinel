# zip given a splat and the method's own block, on a value of unknown type: called with a block and without
def pick(*a) = a[ARGV.size]
def fwd(t, *a, &b) = t.zip(*a, &b)
def sent(t, *a, &b) = t.__send__(:zip, *a, &b)
def anon(t, *, &) = t.zip(*, &)
def mixed(t, x, *a, &b) = t.zip(x, *a, [0], &b)
def outer(t, *a, &b) = fwd(t, *a, &b)

ary = pick([3, 4], 1)
p fwd(ary, [5, 6])
p fwd(ary)
p fwd(ary, [5, 6], [7, 8])
p fwd(ary, *([[1, 2]] * 9))
p(fwd(ary, [5, 6]) { |x| p x })
p fwd(ary, [5, 6]) { |x| break x }
p sent(ary, [5, 6])
sent(ary, [5, 6]) { |a, b| p a + b }
p anon(ary, [5, 6])
anon(ary, [5, 6]) { |x| p x }
p mixed(ary, [5, 6], [7])
p outer(ary, [5, 6])
outer(ary, [5, 6]) { |x| p x }
p fwd(pick(1..3, 1), [5, 6])
p fwd(pick({ a: 1 }, 1), [5])

# a block that may be nil
none = pick(nil, proc { |x| p x })
some = pick(proc { |x| p x }, nil)
p fwd(ary, [5, 6], &none)
p fwd(ary, [5, 6], &some)

begin
  fwd(pick(1, 2), [5])
rescue NoMethodError => e
  puts e.message
end
