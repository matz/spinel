# Rational#div and its kin given a String, an Array or a Hash held in a
# local raise the coerce TypeError, as with the literal.
x = "x"
a = [1]
h = {a: 1}
def t
  yield
rescue => e
  p e
end
t { 1r.div(x) }
t { 1r.modulo(x) }
t { 1r.divmod(a) }
t { 1r.fdiv(h) }
t { 1r.remainder(x) }
t { 1r.div("x") }
t { p 3r.div(2) }
