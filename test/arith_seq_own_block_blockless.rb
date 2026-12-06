# n.step(limit, by, &b), and a Range's step(n, &b), with b the block of a
# method called without one answers the Enumerator::ArithmeticSequence the
# blockless call answers; it walked nothing and answered its receiver. The
# same method called with a block walks the values and answers the receiver.
def t(n, &b) = n.step(10, 3, &b)
e = t(1)
p e.class
p e.to_a
p e
p e.size, e.begin, e.end, e.last, e.exclude_end?
p t(1) { |x| x }
acc = []
t(2) { |x| acc << x }
p acc

def r(&b) = (1..10).step(3, &b)
p r, r.to_a
p r { |x| x }

def f(x, &b) = x.step(2.0, 0.5, &b)
p f(1.0), f(1.0).to_a
p f(1.0) { |x| x }

def k(n, &b) = n.step(by: 2, to: 7, &b)
p k(1), k(1).to_a
acc = []
k(1) { |x| acc << x }
p acc

def u(n, &b) = n.step(3, &b)
p u(1), u(1).size

def fr(&b) = (1.0..2.0).step(0.5, &b)
p fr, fr.to_a
acc = []
fr { |x| acc << x }
p acc

def anon(n, &) = n.step(9, 4, &)
p anon(1), anon(1).to_a
acc = []
anon(1) { |x| acc << x }
p acc
