# the same beside one method of the name that takes no keywords
class One
  def round(n) = n
end
def f(r, *a, **k) = r.round(*a, **k)
p f(2.5, half: :even), f(2.5), f(25, -1, half: :down), f(One.new, 4), f(One.new, half: 1)

# keywords written there, and a count past the builtin's
def g(r, *a) = r.round(*a, half: :even)
def t
  p yield
rescue ArgumentError, TypeError => x
  puts x.class, x.message
end
t { g(2.5) }
t { g(2.5, 1) }
t { g(2.5, 1, 2) }
t { g(One.new) }
t { g(One.new, 1) }
t { f(2.5, 1, 2, half: :up) }
