# Numeric#step with a step held boxed (its kind known only at run time)
# that is not a number raises what CRuby's `step > 0` check raises, before
# the limit is compared; a boxed Integer still walks, and a boxed nil is the
# default step, or, as a positional step with a block, a TypeError.
def t
  yield
  p :none
rescue => e
  p [e.class, e.message]
end
vals = [1, "x", :s, [1], {a: 1}, 1..2, true, false, Time.at(0), nil]
vals.each do |st|
  t { 1.step(2, st) {} }
  t { 1.0.step(2.0, st) {} }
  t { 1.step(2.0, st) {} }
  t { 1.step(2, st).to_a }
  t { 1.0.step(2.0, st).to_a }
  t { 1.step(by: st, to: 2) {} }
  t { (2**70).step(2**70 + 1, st) {} }
  t { 1.step(nil, st) { break } }
  lim = [2, "s"][ARGV.size]
  t { 1.step(lim, st).to_a }
end
log = []
st = ["x", 1][ARGV.size]
t { (log << :recv; 1).step((log << :lim; 2), (log << :step; st)) {} }
p log
