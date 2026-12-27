# A Method of a builtin called with an Integer or Float that may be nil: the
# builtin gets the nil. An Array or a Hash stores and finds it, and an index
# or an operand is refused in the builtin's own words.
def mf(f) = f ? 2.5 : nil
def mi(f) = f ? 1 : nil
def try
  p yield
rescue TypeError, ArgumentError, NoMethodError => e
  p e.class, e.message
end
n = mf(false)
i = mi(false)
a = [0.5]
try { a.method(:push).call(n) }
m = a.method(:push)
try { m.call(n) }
try { m.call(mf(true)) }
try { m.call(1.5, n) }
try { m.call(*[n]) }
p a
s = a.method(:[]=)
try { s.call(0, n) }
try { s.call(0, 3.5) }
try { s.call(i, 3.5) }
p a
ints = [1, 2]
try { ints.method(:[]).call(i) }
try { a.method(:[]).call(i) }
try { a.method(:unshift).call(n) }
try { a.method(:include?).call(n) }
try { ints.method(:include?).call(i) }
try { a.method(:index).call(n) }
try { a.method(:count).call(n) }
try { ints.method(:first).call(i) }
try { a.method(:<<).call(n) }
try { a.method(:delete).call(n) }
try { a.method(:insert).call(0, n) }
try { a.method(:fill).call(n) }
try { ints.method(:unshift).call(i) }
try { ints.method(:<<).call(i) }
try { "abc".method(:[]).call(i) }
try { "abc".method(:*).call(i) }
try { 3.method(:+).call(i) }
try { 3.method(:==).call(i) }
try { 2.5.method(:+).call(n) }
try { 2.5.method(:round).call(i) }
h = {1 => 2.5}
try { h.method(:[]).call(i) }
try { h.method(:key?).call(i) }
try { h.method(:store).call(3, n) }
p h
p a, ints
