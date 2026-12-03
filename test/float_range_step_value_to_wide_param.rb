# The member a Float Range's step by a Float yields, passed to a method that
# also takes another kind and answered back, is the Float.
def id(v) = v
id("x") if ARGV.size > 99
(1.0..2.0).step(0.5) { |x| p id(x) }
def ident(v) = v
ident(:s) if ARGV.size > 99
(1.0..2.0).step(0.5) { |x| p ident(x) }
(1..2.0).step(0.5) { |x| p id(x) }
(0.0...1.0).step(0.25) { |x| p id(x) * 2 }
(1.0..2.0).step(1) { |x| p id(x) }
r = [(1.0..2.0), 1][0]
r.step(0.5) { |x| p id(x) }
