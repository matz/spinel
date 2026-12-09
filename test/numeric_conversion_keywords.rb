# Integer, Float, Rational and Complex with a keyword other than a literal
# `exception: false`
def try
  yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def say(v)
  puts "ran #{v}"
  v
end

on = [true, 1][0]
off = [false, 1][0]
x = ["5", 1][0]

try { p Integer("5", exception: true) }
try { p Integer("zz", exception: true) }
try { p Integer("zz", exception: off) }
try { p Integer("zz", exception: on) }
try { p Integer(x, 16, exception: off) }
try { p Integer("zz", exception: 5) }
try { p Integer(x, arg: 1) }
try { p Integer(say("5"), b: say(1), a: 2) }
try { p Integer(x, exception: false, arg: 1) }
try { p Integer("zz", exception: false) }
opts = { exception: false }
try { p Integer("zz", **opts) }
none = {}
try { p Integer("7", **none) }
try { p Float("1.5", exception: true) }
try { p Float("zz", exception: off) }
try { p Float(x, arg: 1) }
try { p Rational("1/3", exception: true) }
try { p Rational("zz", exception: off) }
try { p Rational(x, arg: 1) }
try { p Complex("1+2i", exception: true) }
try { p Complex(x, arg: 1) }
try { p Kernel.Integer("zz", exception: off) }

# a name sent at run time, with a keyword its other targets take
class Ed
  def key(k, arg: 0) = [k, arg]
  def run(m, k, n) = __send__(m, k, arg: n)
end
try { p Ed.new.run([:key, 1][0], x, 3) }
try { p Ed.new.run([:Integer, 1][0], x, 3) }
try { p Ed.new.run([:Float, 1][0], x, 3) }
