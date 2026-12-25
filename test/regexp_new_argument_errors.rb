# Regexp.new counts the arguments ahead of its keywords, and checks `timeout:`, which is no option
def t
  r = yield
  puts "ok #{r.inspect}"
rescue => e
  puts "#{e.class}: #{e.message}"
end
H0 = {}
S = "a"
t { Regexp.new }
t { Regexp.new(timeout: 1) }
t { Regexp.new(S, timeout: 1) }
t { Regexp.new(S, timeout: 1.5) }
t { Regexp.new(S, timeout: nil) }
t { Regexp.new(S, timeout: "x") }
t { Regexp.new(S, timeout: -1) }
t { Regexp.new(S, timeout: 0) }
t { Regexp.new(S, timeout: :s) }
t { Regexp.new(S, 1, timeout: 0.0 / 0.0) }
t { Regexp.new(S, foo: 1) }
t { Regexp.new(S, 1, H0) }
t { Regexp.new(S, 1, 2) }
t { Regexp.new(S, H0) }
t { Regexp.new(S, **H0) }
t { Regexp.new(/b/i, timeout: 1) }
t { Regexp.new(S, true, timeout: 1) }
t { Regexp.compile(S, 1, timeout: "y") }
t { Regexp.new(1) }
t { [Regexp, 1].first.new("a") }
t { [Regexp, 1].first.new("a", 1) }
t { k = Regexp; k.new("a") }
def s = (puts "src"; "a")
def o = (puts "opt"; 1)
def l = (puts "kw"; 2)
t { Regexp.new(s, o, timeout: l) }
t { Regexp.new(s, o, l) }
t { Regexp.new(timeout: l) }
h = { timeout: -2.5 }
t { Regexp.new("a", **h) }

# the keywords are evaluated after the pattern and the options, and ahead of the compile
def v(x, tag) = (puts(tag); x)
t { Regexp.new("(", timeout: v(1, "kw")) }
t { Regexp.compile(v("(", "pat"), v(1, "opt"), timeout: v(1, "kw")) }
t { Regexp.new("(", timeout: raise("kw")) }
t { Regexp.new(raise("pat"), timeout: v(1, "kw")) }
t { Regexp.new("a", raise("opt"), timeout: v(1, "kw")) }
t { Regexp.new("(", foo: 1) }
t { Regexp.new("(", timeout: -1) }
t { Regexp.new("a", timeout: -1r / 3) }
o = 0
t { Regexp.new("a", o, timeout: (o = 1)) }
m = +"x"
t { Regexp.new(m, timeout: (m << "y"; 1)) }
