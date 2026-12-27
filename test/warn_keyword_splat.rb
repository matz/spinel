# Kernel#warn reads the options of a `**opts`, and refuses a keyword it lacks
$stderr = $stdout
def try
  r = yield
  puts "=> #{r.inspect}"
rescue => e
  puts "#{e.class}: #{e.message}"
end
none = {}
up = { uplevel: 0 }
cat = { category: :deprecated }
exp = { category: :experimental }
bad = { foo: 1 }
badc = { category: :nope }
try { warn("a", **none) }
try { warn("b", **up) }
try { warn("c", **cat) }
try { warn("d", **exp) }
try { warn("e", **bad) }
try { warn("f", **badc) }
try { warn("g", "h", **up) }
try { warn(**up) }
try { warn("i", uplevel: 0, **cat) }
try { warn("j", **up, **cat) }
try { warn("k", **{ uplevel: nil, category: nil }) }
try { warn("l", **{ uplevel: -1 }) }
try { warn("m", **{ "x" => 1 }) }
try { warn("n", **nil) }
Warning[:deprecated] = true
try { warn("o", **cat) }
Warning[:experimental] = false
try { warn("p", **exp) }
o = [up, 1][0]
try { warn("q", **o) }
def fwd(*a, **k) = warn(*a, **k)
try { fwd("r", "s") }
try { fwd("t", uplevel: 0) }
try { fwd("u", foo: 1) }
# written keywords it lacks
try { warn("w", foo: 1) }
try { warn("x", foo: 1, "y" => 2) }
try { warn(foo: 1) }
try { warn("y", **{ "category\0x": :deprecated }) }
try { warn("z", **{ "uplevel\0": 0 }) }
# converted as the written ones are
try { warn("1", **{ uplevel: 0.5 }) }
try { warn("2", **{ uplevel: "0" }) }
try { warn("3", **{ category: "deprecated" }) }
try { warn("4", **{ category: 1 }) }
# the messages run ahead of the options, and with none nothing is checked
def v(x) = (puts "v #{x.inspect}"; x)
try { warn(v("5"), v("6"), **v({ foo: 1 })) }
try { warn(**{ uplevel: -1 }) }
try { warn(*[], **{ category: :nope }) }
try { warn(*%w[7 8], **up) }
# an object that converts to a Hash
class Opts
  def to_hash = { uplevel: 0 }
end
try { warn("9", **Opts.new) }
# the last of a repeated keyword counts
try { warn("10", uplevel: -1, **up) }
try { warn("11", **up, uplevel: nil) }
# a written level beside a `**`
def deprecate(m, **o)
  warn(m, uplevel: 1, **o)
end
try { deprecate("12") }
try { deprecate("13", category: :deprecated) }
Warning[:deprecated] = false
try { deprecate("14", category: :deprecated) }
# the category is checked ahead of the level, and a disabled one leaves the level unread
try { warn("a", **{ uplevel: -1, category: :nope }) }
try { warn("b", **{ uplevel: -1, category: :deprecated }) }
try { warn("c", **{ uplevel: "x", category: :deprecated }) }
try { warn(**{ category: 1 }) }
try { warn(**{ category: :deprecated, uplevel: "x" }) }
$VERBOSE = nil
try { warn("15", **{ uplevel: -1, category: :nope }) }
try { warn("16", **bad) }
# $VERBOSE is read ahead of the level, whose conversion may change it
$VERBOSE = false
class Quiet
  def to_int = ($VERBOSE = nil; 0)
end
try { warn("17", **{ uplevel: Quiet.new }) }
try { warn("18", **{ uplevel: 0 }) }
# ...and the category again after it
$VERBOSE = false
Warning[:deprecated] = true
class Off
  def to_int = (Warning[:deprecated] = false; 0)
end
try { warn("19", **{ category: :deprecated, uplevel: Off.new }) }
