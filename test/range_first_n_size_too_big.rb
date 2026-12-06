# spinel: int64
# Range#first(n) makes its Array of n before it walks: a count past the
# largest Array is ArgumentError, on an endless Range too.
def pass(x) = x
def t
  p yield
rescue ArgumentError, RangeError, TypeError => e
  p e
end
t { pass(1..).first(pass(9223372036854775807)) }
t { pass(0..9223372036854775807).first(pass(9223372036854775807)) }
t { pass(1..3).first(pass(1152921504606846976)) }
t { pass(1.0..2.0).first(pass(9223372036854775807)) }
t { pass("a".."c").first(pass(9223372036854775807)) }
t { pass(1..).first(pass(3)) }
r = (1..)
t { r.first(9223372036854775807) }
t { r.first(3) }
q = 1..3
t { q.first(1152921504606846976) }
t { q.first(5) }
f = 1.0..2.0
t { f.first(9223372036854775807) }
s = "a".."c"
t { s.first(9223372036854775807) }
t { (1..).first(-1) }
t { (1..).take(-1) }
t { (1..).take(3) }
t { (1..).first(9223372036854775807) }
