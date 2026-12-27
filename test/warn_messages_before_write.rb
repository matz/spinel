# Kernel#warn evaluates and renders every message before it writes any
$stderr = $stdout
class Bad; def to_s = raise("to_s"); end
class Say; def to_s = (puts "to_s"; "say"); end
def t
  puts "--"
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
def m(x) = (puts "arg #{x.inspect}"; x)

# a later argument that raises
t { warn("a", Integer("z")) }
t { warn("a", [1, Integer("z")]) }
t { warn("a", *[Integer("z")]) }
t { warn("a", Integer("z"), uplevel: 0) }
t { warn("a", Integer("z"), category: :experimental) }
t { Kernel.warn("a", Integer("z")) }
t { warn(m("a"), m(nil), m(["b", "c"])) }

# a later message whose to_s raises or writes
t { warn("a", Bad.new) }
t { warn("a", Say.new) }
t { warn(Say.new, Say.new) }
t { warn(["a", Bad.new]) }
t { warn("a", Bad.new, category: [:experimental, 1][0]) }

# a later argument that changes an earlier message
t { a = ["p"]; warn(a, (a << "q"; "r")) }
t { b = +"m"; warn(b, b.replace("n")) }

# what is written
e = []
n = nil
a = ["x", ["y", nil]]
s = "z\n"
t { warn(e) }
t { warn(e, n) }
t { warn("a", e) }
t { warn("a", a, s) }
t { warn("a", *e) }
t { warn(*e) }
t { warn(*a) }
t { warn("a\n", s, s) }
t { p warn("a", n) }

# the messages' encodings must be compatible
bin = "\xff".b
utf = "é"
t { warn(bin, utf) }
t { warn(utf, bin) }
t { warn([utf, bin]) }
t { warn("a\0b", utf) }

$VERBOSE = nil
t { warn("a", m("b")) }
