# String#scan with a pattern only the run time knows searches the String as
# its block leaves it, as with a literal pattern: an upcase! in the block is
# seen by the next match, and a change of length raises.
def f(t, acc, re)
  t.scan(re) { |m| m << "!"; acc << m; t.upcase! if acc.size == 1 }
  acc
end
p f(+"abc", [], Regexp.new("."))

def g(t, acc)
  t.method(:scan).call(/./) { |m| m << "!"; acc << m; t.upcase! if acc.size == 1 }
  acc
end
p g(+"abc", [])

def rows(t, re)
  out = []
  t.scan(re) { |a, b| out << [a, b]; t.upcase! }
  out
end
p rows(+"a1b2", Regexp.new("([a-z])(\\d)", Regexp::IGNORECASE))

def grow(t, re)
  t.scan(re) { t << "z" }
rescue RuntimeError => e
  p e.message
end
grow(+"ab", Regexp.new("."))
