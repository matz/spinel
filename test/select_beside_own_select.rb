# `select` on a builtin beside a class of the program with its own `select`:
# through a splat with keywords, through a send, and on a delegator. Kernel has
# a `select` too, a private function of one to four arguments, whose counts are
# not an Array's.
class Q
  def select(&b) = 1
end
def f(t, *a, **k, &b) = t.select(*a, **k, &b)
def g(t, *a, &b) = t.select(*a, &b)
def h(t, &b) = t.select(&b)
def i(t, m, *a, &b) = t.__send__(m, *a, &b)
def j(t, m, &b) = t.__send__(m, &b)
def k(t, m, *a, **kw, &b) = t.__send__(m, *a, **kw, &b)
def l(t, m, &b) = t.public_send(m, &b)
def try
  p yield
rescue NoMethodError, ArgumentError => e
  puts e.message
end
a = [3, 4, 5]
try { f(Q.new) { 1 } }
try { f(a) { |x| x > 3 } }
try { g(a) { |x| x > 3 } }
try { h(a) { |x| x > 3 } }
try { i(a, :select) { |x| x > 3 } }
try { j(a, :select) { |x| x > 3 } }
try { k(a, :select) { |x| x > 3 } }
try { l(a, :select) { |x| x > 3 } }
try { g({ a: 1, b: 2 }) { |k, v| v > 1 } }
try { i({ a: 1, b: 2 }, :select) { |k, v| v > 1 } }
try { g(1) { } }

# other builtins beside a class's own, with an empty keyword rest
class W
  def map(&b) = 1
  def first(*a) = [:q, a]
  def join(s) = s
  def fetch(*a, **k) = [a, k]
end
def m0(t, *a, **k, &b) = t.map(*a, **k, &b)
def m1(t, **k, &b) = t.map(**k, &b)
def f0(t, *a, **k) = t.first(*a, **k)
def f1(t, **k) = t.first(**k)
def j0(t, *a, **k) = t.join(*a, **k)
def h0(t, *a, **k) = t.fetch(*a, **k)
def r0(t, *a, **k, &b) = t.reject(*a, **k, &b)
l = [3, 4]
try { m0(W.new) { 1 } }
try { m0(l) { |x| x + 1 } }
try { m1(l) { |x| x + 1 } }
try { f0(W.new, 1, b: 2) }
try { f0(l) }
try { f0(l, 1) }
try { f1(l) }
try { j0(l, "-") }
try { h0(l, 1) }
try { h0({ a: 1 }, :a) }
try { h0({ a: 1 }, :b, 3) }
try { r0(l) { |x| x > 3 } }

# Kernel's own
def ksel(*a) = select(*a)
def ks(*a) = Kernel.select(*a)
def ms(m, *a) = Kernel.send(m, *a)
r, w = IO.pipe
w.write "x"
try { ksel([r], nil, nil, 0)[0] == [r] }
try { ks([r])[0] == [r] }
try { ks([r], [w], nil, 1).map(&:size) }
try { ksel }
try { ks }
try { ks(1, 2, 3, 4, 5) }
try { ms(:select, [r], nil, nil, 0).size }
