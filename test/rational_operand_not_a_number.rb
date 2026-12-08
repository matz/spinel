# A Rational given an operand that is no number, and Float#step given a
# limit that is no number: CRuby's TypeError for each
def t
  yield
rescue => e
  p e
end
t { 1r.div("x") }
t { 1r.divmod(:s) }
t { 1r.modulo([1]) }
t { 1r.fdiv(true) }
t { 1r.div(nil) }
t { 1r.round("x") }
t { 1r.floor(nil) }
t { 1r.between?("a", 2) }
t { 1r.clamp("a", 2) }
t { 1r.remainder("x") }
t { 1r.pow("x") }
t { 1r.truncate("x") }
p 7r.div(2), 7r.divmod(2), 7r.modulo(2), 7r.fdiv(2)
r = 1r
t { r + "x" }
t { r - nil }
t { r * :s }
t { r / [1] }
t { r % true }
t { 1r / "x" }
t { 5.0.step("a") { } }
t { 5.0.step(true) { } }
t { 5.0.step(:s) { } }
t { 5.0.step([1]) { } }
t { 5.step("a") { } }
t { r + 1 }
