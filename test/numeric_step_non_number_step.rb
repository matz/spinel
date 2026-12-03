# Numeric#step with a step that is not a number raises what CRuby's
# `step > 0` check raises, before the limit is compared: a String, a Symbol
# or a Time is the failed comparison's ArgumentError, a value with no `>`
# the coercion's TypeError, whether the step is a literal, a local, a
# parenthesized expression or the by: keyword.
def t
  yield
  p :none
rescue => e
  p [e.class, e.message]
end
s = "0.5"
y = :a
tm = Time.at(0)
a = [1]
h = {a: 1}
r = 1..2
f = false
t { 1.0.step(2.0, s) {} }
t { 1.step(2, s) {} }
t { 1.step(2.0, s) {} }
t { 1.0.step(2, s) {} }
t { 1.step(2, (0; "1")) {} }
t { 1.0.step(2.0, "0.5") {} }
t { 1.step(2, "1") {} }
t { 1.step(2, :a) {} }
t { 1.step(2, y) {} }
t { 1.0.step(2.0, y) {} }
t { 1.step(2, tm) {} }
t { 1.step(2, a) {} }
t { 1.0.step(2.0, a) {} }
t { 1.step(2, []) {} }
t { 1.step(2, h) {} }
t { 1.step(2, {}) {} }
t { 1.step(2, r) {} }
t { 1.step(2, f) {} }
t { 1.step(2, true) {} }
t { 1.step("x", s) {} }
t { 1.step(by: s, to: 2) {} }
t { 1.0.step(2.0, by: s) {} }
t { 1.step(by: "1") {} }
t { (2**70).step(2**71, s) {} }
t { 1.step(2, s).to_a }
t { 1.0.step(2.0, s).to_a }
log = []
t { (log << :recv; 1).step((log << :lim; 2), (log << :step; s)) {} }
p log
t { 1.step(2, 1) { |i| p i } }
t { 1.0.step(2.0, 0.5) { |i| p i } }
