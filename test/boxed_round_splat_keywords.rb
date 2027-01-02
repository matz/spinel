# round's own keywords handed on behind a splat to a value of any class, beside methods of the program's of the name
class Rest
  def round(*a, **k) = [:r, a, k]
end
class Opt
  def round(n = 0, half: nil) = [:e, n, half]
end
class One
  def round(n) = n
end
def f(r, *a, **k) = r.round(*a, **k)
def t
  p yield
rescue ArgumentError, TypeError, NoMethodError => x
  puts x.class, x.message
end
[2.5, 25, 5r / 2, Rest.new, Opt.new].each do |r|
  t { f(r) }
  t { f(r, half: :even) }
  t { f(r, -1, half: :down) }
  t { f(r, 1) }
end
t { f(One.new, 4) }
t { f(One.new, half: 1) }
t { f(One.new, 1, half: 1) }
t { f(One.new) }
t { f(2.5, 1, 2) }
t { f(2.5, half: :bad) }
t { f("a", half: :even) }
t { f(nil, 1) }

class Box
  def initialize(a) = @a = a
  def round(...) = @a.round(...)
end
class Sub < Box
  def round = super(half: :even)
end
p Box.new(2.5).round, Sub.new(2.5).round, Box.new(One.new).round(4)
