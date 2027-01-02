# strip, lstrip and rstrip with selectors, or with a splat that may hold some, on
# a receiver whose class is not known: what the Symbol's own Proc calls.
def t(a, *r)
  yield a, *r
rescue NoMethodError, ArgumentError, TypeError => e
  "#{e.class}: #{e.message}"
end
V = [" aXb ", 3, [1]]
p(t(V[0]) { |a, *r| a.strip(*r) })
p(t(V[0], " a") { |a, *r| a.lstrip(*r) })
p(t(V[0], " b", "^c") { |a, *r| a.rstrip(*r) })
p(t(V[0]) { |a| a.strip(" a") })
p(t(V[0]) { |a| a.strip })
p(t(V[1]) { |a, *r| a.strip(*r) })
p(t(V[2], 1) { |a, *r| a.strip(*r) })
p(t(V[0], 1) { |a, *r| a.strip(*r) })
def many(*r) = "abcdefghijxk".strip(*r)
p many, many("a-z", "^x"), many(*(["a-k"] * 10))
def hold(c) = c
p hold(:strip.to_proc).call(" a "), hold(:lstrip.to_proc).call("  a", " "), [" b "].map(&hold(:rstrip.to_proc))
class T
  def strip(n = 0, *r) = [n, r]
end
def any(o, *r) = o.strip(*r)
p any(T.new, 1, 2), any(T.new), any(" z "), any("xzx", "x")
def nb(a, *r)
  a.strip(*r)
rescue NoMethodError => e
  e.message
end
p nb(3), nb([1], "a"), nb(nil)
