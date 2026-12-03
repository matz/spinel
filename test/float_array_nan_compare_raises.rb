# max, min, minmax, max(n), min(n), sort and sort! on an Array of Floats
# that holds NaN raise ArgumentError, as CRuby's comparisons do: NaN
# compares with no Float. A NaN alone is compared with nothing.

def t
  r = yield
  p r
rescue ArgumentError => e
  p e.message
end

def raised?
  yield
  :no
rescue ArgumentError
  :raised
end

a = [1.0, Float::NAN]
t { a.max }
t { a.min }
t { a.minmax }
t { a.max(1) }
t { a.min(1) }
t { a.max(5) }
t { a.sort }

b = [Float::NAN, 1.0]
t { b.max }
t { b.min }
t { b.minmax }
t { b.sort }
t { [Float::NAN, 1.0].sort }
t { b.dup.sort! }
p b

c = [3.0, 2.0, Float::NAN, 1.0]
p raised? { c.max }
p raised? { c.min }
p raised? { c.minmax }
p raised? { c.max(2) }
p raised? { c.min(2) }
p raised? { c.sort }
p raised? { c.sort.reverse }
p raised? { c.dup.sort! }
p c

# a NaN alone, or no NaN at all
n = [Float::NAN]
t { n.max }
t { n.min }
t { n.max(1) }
t { n.sort }
d = [2.5, -1.0, 0.5]
t { d.max }
t { d.min }
t { d.minmax }
t { d.max(2) }
t { d.min(2) }
t { d.sort }
e = []
e << 1.5
t { e.max }

# a NaN made at run time
x = 0.0 / 0.0
f = [1.0, x, 2.0]
p raised? { f.max }
p raised? { f.sort }
t { [2.0, x].max }
