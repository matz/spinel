# == on a value of more than one type whose class undefines ==: != and ===
# call it too (=== past the same object), so each raises NoMethodError.
class E
  def initialize(v = 0); @v = v; end
  undef_method :==
end
class F < E; end
class G; end
q = E.new(1)
q = "s" if ARGV.size > 99
def t
  yield
rescue NoMethodError => x
  x.message
end
p t { q === q }
p t { q == q }
p t { [q].include?(q) }
p t { [q].include?(E.new(2)) }
p t { [q, 1].index(1) }
r = F.new
r = 2 if ARGV.size > 99
p t { r == F.new }, t { r != r }
g = G.new
g = "s" if ARGV.size > 99
p t { g == G.new }, t { g == g }, t { g === g }
s = "s"
s = q if ARGV.size > 99
p t { s == "s" }, t { s === "s" }
p t { q != E.new(1) }, t { q === E.new(1) }
